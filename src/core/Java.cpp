#include "Java.h"
#include "Settings.h"
#include "Net.h"
#include "Zip.h"
#include <QProcess>
#include <QStandardPaths>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSysInfo>

namespace Java {

QString javaExeName() {
#ifdef Q_OS_WIN
    return "java.exe";
#else
    return "java";
#endif
}

JavaInfo probe(const QString &javaExe) {
    JavaInfo info;
    info.path = javaExe;
    if (!QFileInfo::exists(javaExe)) return info;
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(javaExe, {"-version"});
    if (!p.waitForStarted(5000)) return info;
    if (!p.waitForFinished(10000)) { p.kill(); return info; }
    QString out = QString::fromUtf8(p.readAllStandardOutput());
    QRegularExpression rx("version \"([^\"]+)\"");
    auto m = rx.match(out);
    if (!m.hasMatch()) return info;
    info.version = m.captured(1);
    QStringList parts = info.version.split('.');
    if (parts.first() == "1" && parts.size() > 1) info.major = parts[1].toInt();
    else info.major = parts.first().toInt();
    info.valid = info.major > 0;
    return info;
}

static void addCandidate(QStringList &list, const QString &path) {
    if (!path.isEmpty() && QFileInfo::exists(path) && !list.contains(path))
        list << path;
}

QList<JavaInfo> detect() {
    Settings &s = Settings::instance();
    QString exe = javaExeName();
    QStringList candidates;

    if (!s.javaPath.isEmpty()) {
        QFileInfo fi(s.javaPath);
        if (fi.isDir()) addCandidate(candidates, s.javaPath + "/bin/" + exe);
        else addCandidate(candidates, s.javaPath);
    }
    QString jh = qEnvironmentVariable("JAVA_HOME");
    if (!jh.isEmpty()) addCandidate(candidates, jh + "/bin/" + exe);
    QString onPath = QStandardPaths::findExecutable("java");
    addCandidate(candidates, onPath);

    // 自动下载的运行时
    QDir rt(s.runtimesDir());
    if (rt.exists()) {
        for (const auto &d : rt.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            QDir sub(rt.absoluteFilePath(d));
            // 递归找 bin/java
            std::function<void(const QString &)> scan = [&](const QString &dir) {
                QDir dd(dir);
                addCandidate(candidates, dir + "/bin/" + exe);
                for (const auto &c : dd.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
                    scan(dir + "/" + c);
            };
            scan(sub.absolutePath());
        }
    }

#ifdef Q_OS_WIN
    for (const char *base : {"C:/Program Files/Java", "C:/Program Files/Eclipse Adoptium",
                             "C:/Program Files/Microsoft", "C:/Program Files (x86)/Java"}) {
        QDir b(base);
        for (const auto &d : b.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            addCandidate(candidates, QString(base) + "/" + d + "/bin/" + exe);
    }
#elif defined(Q_OS_MACOS)
    for (const char *base : {"/Library/Java/JavaVirtualMachines",
                             "/System/Library/Java/JavaVirtualMachines"}) {
        QDir b(base);
        for (const auto &d : b.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            addCandidate(candidates, QString(base) + "/" + d + "/Contents/Home/bin/" + exe);
    }
    addCandidate(candidates, QDir::homePath() + "/Library/Java/JavaVirtualMachines");
#else
    QDir b("/usr/lib/jvm");
    for (const auto &d : b.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        addCandidate(candidates, "/usr/lib/jvm/" + d + "/bin/" + exe);
#endif

    QList<JavaInfo> result;
    for (const auto &c : candidates) {
        JavaInfo info = probe(c);
        if (info.valid) result.append(info);
    }
    return result;
}

JavaInfo bestFor(int requiredMajor) {
    QList<JavaInfo> all = detect();
    JavaInfo best;
    // 优先精确匹配
    for (const auto &j : all) if (j.major == requiredMajor) return j;
    // 老版本（<=8）只能用 8；其余取 >= 需求的最小版本
    if (requiredMajor <= 8) {
        for (const auto &j : all) if (j.major == 8) return j;
        return best;
    }
    for (const auto &j : all) {
        if (j.major >= requiredMajor) {
            if (!best.valid || j.major < best.major) best = j;
        }
    }
    return best;
}

static int adoptiumFeature(int major) {
    if (major <= 8) return 8;
    if (major <= 11) return 11;
    if (major <= 17) return 17;
    return 21;
}

QString ensureJava(int requiredMajor, std::function<void(QString)> log, QString *err) {
    JavaInfo best = bestFor(requiredMajor);
    if (best.valid) return best.path;

    int feat = adoptiumFeature(requiredMajor);
    QString os, arch, ext;
#ifdef Q_OS_WIN
    os = "windows"; ext = "zip";
#elif defined(Q_OS_MACOS)
    os = "mac"; ext = "tar.gz";
#else
    os = "linux"; ext = "tar.gz";
#endif
    arch = QSysInfo::currentCpuArchitecture().contains("arm") ? "aarch64" : "x64";

    QString url = QStringLiteral("https://api.adoptium.net/v3/binary/latest/%1/ga/%2/%3/jre/hotspot/normal/eclipse")
                      .arg(feat).arg(os, arch);
    if (log) log(QStringLiteral("未检测到 Java %1，正在自动下载 Temurin JRE %2 ...").arg(requiredMajor).arg(feat));
    Settings &s = Settings::instance();
    QString dest = s.runtimesDir() + "/jre" + QString::number(feat);
    QString pkg = s.runtimesDir() + "/jre" + QString::number(feat) + "." + ext;
    QDir().mkpath(s.runtimesDir());

    bool ok = false;
    QByteArray data = Net::getSync(url, &ok, 600000);
    if (!ok || data.size() < 1000000) {
        if (err) *err = QStringLiteral("Java 自动下载失败，请手动安装 Java %1 或在设置中指定路径").arg(requiredMajor);
        return QString();
    }
    QFile f(pkg);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (err) *err = QStringLiteral("无法写入 Java 安装包");
        return QString();
    }
    f.write(data); f.close();
    if (log) log(QStringLiteral("下载完成，正在解压 ..."));
    bool extracted = (ext == "zip") ? Zip::extractZip(pkg, dest) : Zip::extractTarGz(pkg, dest);
    QFile::remove(pkg);
    if (!extracted) {
        if (err) *err = QStringLiteral("Java 解压失败");
        return QString();
    }
    // 查找 bin/java
    QString exe = javaExeName();
    QString found;
    std::function<void(const QString &)> scan = [&](const QString &dir) {
        if (!found.isEmpty()) return;
        QString cand = dir + "/bin/" + exe;
        if (QFileInfo::exists(cand)) { found = cand; return; }
        QDir dd(dir);
        for (const auto &c : dd.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            scan(dir + "/" + c);
    };
    scan(dest);
    if (found.isEmpty()) {
        if (err) *err = QStringLiteral("解压后未找到 java 可执行文件");
        return QString();
    }
#ifndef Q_OS_WIN
    QFile::setPermissions(found, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner |
                                 QFile::ReadGroup | QFile::ExeGroup | QFile::ReadOther | QFile::ExeOther);
#endif
    if (log) log(QStringLiteral("Java 就绪: %1").arg(found));
    return found;
}

} // namespace Java