#include "Minecraft.h"
#include "Settings.h"
#include "Java.h"
#include "Auth.h"
#include "Zip.h"
#include <QtConcurrent/QtConcurrent>
#include <QThreadPool>
#include <QFuture>
#include <QMutex>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QCryptographicHash>
#include <QSysInfo>
#include <QRegularExpression>
#include <atomic>

namespace {

QMutex g_manifestMutex;
QJsonObject g_manifest;

QString osName() {
#ifdef Q_OS_WIN
    return "windows";
#elif defined(Q_OS_MACOS)
    return "osx";
#else
    return "linux";
#endif
}
QString osArch() {
    return QSysInfo::currentCpuArchitecture().contains("arm") ? "arm64" :
           (QSysInfo::currentCpuArchitecture() == "i386" ? "x86" : "x64");
}

QString subst(QString s, const QHash<QString, QString> &m) {
    for (auto it = m.begin(); it != m.end(); ++it)
        s.replace("${" + it.key() + "}", it.value());
    return s;
}

bool ruleMatches(const QJsonObject &rule) {
    if (rule.contains("os")) {
        QJsonObject os = rule.value("os").toObject();
        if (os.contains("name") && os.value("name").toString() != osName()) return false;
        if (os.contains("arch") && os.value("arch").toString() != osArch()) return false;
        if (os.contains("version")) {
            QRegularExpression rx(os.value("version").toString());
            if (!rx.match(QSysInfo::kernelVersion()).hasMatch()) return false;
        }
    }
    if (rule.contains("features")) {
        QJsonObject f = rule.value("features").toObject();
        // 默认不启用 demo / 自定义分辨率 / quick play 等特性
        for (auto it = f.begin(); it != f.end(); ++it)
            if (it.value().toBool(false)) return false;
    }
    return true;
}

bool rulesAllow(const QJsonValue &rulesVal) {
    if (!rulesVal.isArray()) return true;
    bool allow = true;
    for (const auto &rv : rulesVal.toArray()) {
        QJsonObject rule = rv.toObject();
        if (ruleMatches(rule))
            allow = (rule.value("action").toString() == "allow");
    }
    return allow;
}

// 将 arguments 数组（字符串或 {rules,value}）展开为字符串列表
QStringList expandArgs(const QJsonValue &arr, const QHash<QString, QString> &m) {
    QStringList out;
    for (const auto &v : arr.toArray()) {
        if (v.isString()) {
            out << subst(v.toString(), m);
        } else if (v.isObject()) {
            QJsonObject o = v.toObject();
            if (!rulesAllow(o.value("rules"))) continue;
            QJsonValue val = o.value("value");
            if (val.isString()) out << subst(val.toString(), m);
            else if (val.isArray())
                for (const auto &s : val.toArray()) out << subst(s.toString(), m);
        }
    }
    return out;
}

QJsonObject mergeVersion(const QJsonObject &child, const QJsonObject &parent) {
    QJsonObject m = parent;
    // 直接覆盖项
    for (const char *key : {"mainClass", "assets", "assetIndex", "downloads",
                            "javaVersion", "type", "releaseTime", "minecraftArguments"}) {
        if (child.contains(key)) m[key] = child[key];
    }
    m["id"] = child.value("id");
    // arguments：父在前，子追加
    QJsonObject pa = parent.value("arguments").toObject();
    QJsonObject ca = child.value("arguments").toObject();
    QJsonObject args;
    QJsonArray jvm = pa.value("jvm").toArray();
    for (const auto &v : ca.value("jvm").toArray()) jvm.append(v);
    QJsonArray game = pa.value("game").toArray();
    for (const auto &v : ca.value("game").toArray()) game.append(v);
    args["jvm"] = jvm; args["game"] = game;
    if (!jvm.isEmpty() || !game.isEmpty()) m["arguments"] = args;
    // libraries：子在前，父在后
    QJsonArray libs = child.value("libraries").toArray();
    for (const auto &v : parent.value("libraries").toArray()) libs.append(v);
    m["libraries"] = libs;
    return m;
}

bool writeBytes(const QString &path, const QByteArray &data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    bool ok = f.write(data) == data.size();
    f.close();
    return ok;
}

bool sha1Ok(const QString &path, const QString &sha1) {
    if (sha1.isEmpty()) return true;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    QString h = QString(QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha1).toHex());
    f.close();
    return h == sha1;
}

// 并发下载（同步阻塞，须在 QtConcurrent 工作线程内调用）
bool parDownload(const QList<DownloadItem> &items,
                      std::function<void(int, int)> progress,
                      std::function<void(QString)> log) {
    if (items.isEmpty()) { if (progress) progress(0, 0); return true; }
    QThreadPool pool;
    pool.setMaxThreadCount(16);
    std::atomic<int> done{0};
    std::atomic<bool> allOk{true};
    int total = items.size();
    QList<QFuture<void>> futures;
    for (const auto &it : items) {
        futures << QtConcurrent::run(&pool, [it, &done, &allOk, total, progress, log]() {
            if (QFile::exists(it.path) && sha1Ok(it.path, it.sha1)) {
                int d = ++done; if (progress) progress(d, total); return;
            }
            bool ok = false;
            QByteArray data = Net::getSync(Settings::instance().mirrorUrl(it.url), &ok, 120000);
            if (!ok) data = Net::getSync(it.url, &ok, 120000);
            if (ok && !it.sha1.isEmpty()) {
                QString h = QString(QCryptographicHash::hash(data, QCryptographicHash::Sha1).toHex());
                ok = (h == it.sha1);
            }
            if (ok) ok = writeBytes(it.path, data);
            if (!ok) { allOk = false; if (log) log(QStringLiteral("下载失败: %1").arg(it.url)); }
            int d = ++done;
            if (progress) progress(d, total);
        });
    }
    for (auto &f : futures) f.waitForFinished();
    return allOk;
}

QString classifierFor(const QJsonObject &lib) {
    QJsonObject natives = lib.value("natives").toObject();
    QString key = osName();
    if (!natives.contains(key)) return QString();
    QString cls = natives.value(key).toString();
    cls.replace("${arch}", osArch() == "x86" ? "32" : "64");
    return cls;
}

} // anon

// ---------------- MC 命名空间 ----------------
namespace MC {

bool parallelDownload(const QList<DownloadItem> &items,
                      std::function<void(int, int)> progress,
                      std::function<void(QString)> log) {
    return parDownload(items, progress, log);
}

void cacheManifest(const QJsonObject &manifest) {
    QMutexLocker lk(&g_manifestMutex);
    g_manifest = manifest;
}

QString manifestUrlFor(const QString &id) {
    QMutexLocker lk(&g_manifestMutex);
    for (const auto &v : g_manifest.value("versions").toArray()) {
        QJsonObject o = v.toObject();
        if (o.value("id").toString() == id) return o.value("url").toString();
    }
    return QString();
}

QJsonObject resolveVersionJson(const QString &id, QString *err) {
    Settings &s = Settings::instance();
    QString path = s.versionsDir() + "/" + id + "/" + id + ".json";
    QJsonObject obj;
    if (QFile::exists(path)) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) {
            obj = QJsonDocument::fromJson(f.readAll()).object();
            f.close();
        }
    }
    if (obj.isEmpty()) {
        QString url = manifestUrlFor(id);
        if (url.isEmpty()) { if (err) *err = QStringLiteral("找不到版本 %1 的下载地址").arg(id); return {}; }
        bool ok = false;
        QByteArray data = Net::getSync(s.mirrorUrl(url), &ok);
        if (!ok) data = Net::getSync(url, &ok);
        if (!ok) { if (err) *err = QStringLiteral("下载版本 JSON 失败: %1").arg(id); return {}; }
        obj = QJsonDocument::fromJson(data).object();
        writeBytes(path, data);
    }
    if (obj.isEmpty()) { if (err) *err = QStringLiteral("版本 JSON 解析失败: %1").arg(id); return {}; }
    QString parent = obj.value("inheritsFrom").toString();
    if (!parent.isEmpty()) {
        QJsonObject p = resolveVersionJson(parent, err);
        if (p.isEmpty()) return {};
        obj = mergeVersion(obj, p);
    }
    return obj;
}

bool downloadVersionFiles(const QJsonObject &merged, const QString &id,
                          std::function<void(int, int)> progress,
                          std::function<void(QString)> log, QString *err) {
    Settings &s = Settings::instance();
    QList<DownloadItem> items;
    QList<QPair<QString, QString>> nativeJars;   // jar路径 -> 解压目标
    QStringList nativeExcludes;

    // 客户端 jar
    QJsonObject client = merged.value("downloads").toObject().value("client").toObject();
    QString jarPath = s.versionsDir() + "/" + id + "/" + id + ".jar";
    if (!client.isEmpty())
        items.append({client.value("url").toString(), jarPath,
                      client.value("sha1").toString(), client.value("size").toInteger()});

    // 依赖库
    for (const auto &lv : merged.value("libraries").toArray()) {
        QJsonObject lib = lv.toObject();
        if (!rulesAllow(lib.value("rules"))) continue;
        QJsonObject dl = lib.value("downloads").toObject();
        QJsonObject art = dl.value("artifact").toObject();
        if (!art.isEmpty() && !art.value("path").toString().isEmpty()) {
            items.append({art.value("url").toString(),
                          s.librariesDir() + "/" + art.value("path").toString(),
                          art.value("sha1").toString(), art.value("size").toInteger()});
        }
        QString cls = classifierFor(lib);
        if (!cls.isEmpty()) {
            QJsonObject cl = dl.value("classifiers").toObject().value(cls).toObject();
            if (!cl.isEmpty()) {
                QString np = s.librariesDir() + "/" + cl.value("path").toString();
                items.append({cl.value("url").toString(), np,
                              cl.value("sha1").toString(), cl.value("size").toInteger()});
                nativeJars.append({np, s.nativesDir(id)});
                for (const auto &e : lib.value("extract").toObject().value("exclude").toArray())
                    nativeExcludes << e.toString();
            }
        }
    }

    // 资源索引
    QJsonObject ai = merged.value("assetIndex").toObject();
    QString assetId = ai.value("id").toString();
    QString indexPath = s.assetsDir() + "/indexes/" + assetId + ".json";
    if (!ai.isEmpty())
        items.append({ai.value("url").toString(), indexPath,
                      ai.value("sha1").toString(), ai.value("size").toInteger()});

    if (!parDownload(items, progress, log)) {
        if (err) *err = QStringLiteral("部分游戏文件下载失败，请重试或切换下载源");
        return false;
    }

    // 解压 natives
    for (const auto &nj : nativeJars) {
        QStringList entries = Zip::listZip(nj.first);
        for (const auto &name : entries) {
            if (name.endsWith('/')) continue;
            bool skip = false;
            for (const auto &ex : nativeExcludes) if (name.startsWith(ex)) { skip = true; break; }
            if (skip) continue;
            bool ok = false;
            QByteArray data = Zip::readEntry(nj.first, name, &ok);
            if (ok) writeBytes(nj.second + "/" + name, data);
        }
    }

    // 资源对象
    QFile inf(indexPath);
    if (inf.open(QIODevice::ReadOnly)) {
        QJsonObject idx = QJsonDocument::fromJson(inf.readAll()).object();
        inf.close();
        QJsonObject objs = idx.value("objects").toObject();
        QList<DownloadItem> assetItems;
        for (auto it = objs.begin(); it != objs.end(); ++it) {
            QString hash = it.value().toObject().value("hash").toString();
            qint64 sz = it.value().toObject().value("size").toInteger();
            if (hash.size() < 2) continue;
            QString sub = hash.left(2);
            QString url = "https://resources.download.minecraft.net/" + sub + "/" + hash;
            assetItems.append({url, s.assetsDir() + "/objects/" + sub + "/" + hash, hash, sz});
        }
        if (!parDownload(assetItems, progress, log)) {
            if (err) *err = QStringLiteral("部分资源文件下载失败");
            return false;
        }
        // 虚拟/旧版资源映射
        bool virtualAssets = idx.value("virtual").toBool(false) || assetId == "legacy";
        if (virtualAssets) {
            QString vroot = s.assetsDir() + "/virtual/" + assetId;
            for (auto it = objs.begin(); it != objs.end(); ++it) {
                QString hash = it.value().toObject().value("hash").toString();
                if (hash.size() < 2) continue;
                QString src = s.assetsDir() + "/objects/" + hash.left(2) + "/" + hash;
                QString dst = vroot + "/" + it.key();
                if (QFile::exists(src) && !QFile::exists(dst)) {
                    QDir().mkpath(QFileInfo(dst).absolutePath());
                    QFile::copy(src, dst);
                }
            }
        }
    }
    return true;
}

bool ensureVanilla(const QString &id, const QString &url,
                   std::function<void(int, int)> progress,
                   std::function<void(QString)> log, QString *err) {
    Settings &s = Settings::instance();
    // 先确保版本 JSON 存在
    QString jsonPath = s.versionsDir() + "/" + id + "/" + id + ".json";
    if (!QFile::exists(jsonPath)) {
        QString u = url.isEmpty() ? manifestUrlFor(id) : url;
        if (u.isEmpty()) { if (err) *err = QStringLiteral("无版本下载地址"); return false; }
        bool ok = false;
        QByteArray data = Net::getSync(s.mirrorUrl(u), &ok);
        if (!ok) data = Net::getSync(u, &ok);
        if (!ok) { if (err) *err = QStringLiteral("下载版本 JSON 失败"); return false; }
        writeBytes(jsonPath, data);
    }
    QJsonObject merged = resolveVersionJson(id, err);
    if (merged.isEmpty()) return false;
    return downloadVersionFiles(merged, id, progress, log, err);
}

} // namespace MC

// ---------------- Minecraft 类 ----------------
Minecraft::Minecraft(QObject *parent) : QObject(parent) {}

void Minecraft::fetchManifest() {
    QtConcurrent::run([this]() {
        Settings &s = Settings::instance();
        QString url = "https://piston-meta.mojang.com/mc/game/version_manifest_v2.json";
        bool ok = false;
        QByteArray data = Net::getSync(s.mirrorUrl(url), &ok);
        if (!ok) data = Net::getSync(url, &ok);
        if (!ok) { emit manifestError(QStringLiteral("无法获取版本清单，请检查网络")); return; }
        QJsonObject manifest = QJsonDocument::fromJson(data).object();
        MC::cacheManifest(manifest);
        QList<VersionEntry> list;
        QStringList installed;
        QDir vd(s.versionsDir());
        for (const auto &d : vd.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            if (QFile::exists(s.versionsDir() + "/" + d + "/" + d + ".json")) installed << d;
        for (const auto &v : manifest.value("versions").toArray()) {
            QJsonObject o = v.toObject();
            VersionEntry e;
            e.id = o.value("id").toString();
            e.type = o.value("type").toString();
            e.url = o.value("url").toString();
            e.releaseTime = o.value("releaseTime").toString();
            e.installed = installed.contains(e.id);
            list.append(e);
        }
        emit manifestReady(list);
    });
}

QList<VersionEntry> Minecraft::installedVersions() const {
    Settings &s = Settings::instance();
    QList<VersionEntry> list;
    QDir vd(s.versionsDir());
    for (const auto &d : vd.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QString jp = s.versionsDir() + "/" + d + "/" + d + ".json";
        if (!QFile::exists(jp)) continue;
        VersionEntry e; e.id = d; e.installed = true;
        QFile f(jp);
        if (f.open(QIODevice::ReadOnly)) {
            QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
            e.type = o.value("type").toString("release");
            e.inheritsFrom = o.value("inheritsFrom").toString();
            f.close();
        }
        list.append(e);
    }
    return list;
}

void Minecraft::installVersion(const QString &id, const QString &url) {
    QtConcurrent::run([this, id, url]() {
        emit installLog(QStringLiteral("开始安装 %1 ...").arg(id));
        QString err;
        bool ok = MC::ensureVanilla(id, url,
            [this](int d, int t) { emit installProgress(d, t); },
            [this](QString s) { emit installLog(s); }, &err);
        emit installFinished(ok, ok ? QString() : err);
    });
}

void Minecraft::stopGame() { if (m_proc) m_proc->kill(); }

void Minecraft::launch(const QString &versionId, const Account &acc) {
    if (isRunning()) { emit launchError(QStringLiteral("游戏已在运行")); return; }
    Account account = acc;
    QtConcurrent::run([this, versionId, account]() mutable {
        Settings &s = Settings::instance();
        emit gameLog(QStringLiteral("正在准备 %1 ...").arg(versionId));
        QString err;
        QJsonObject merged = MC::resolveVersionJson(versionId, &err);
        if (merged.isEmpty()) { emit launchError(err); return; }
        // 补全缺失文件
        if (!MC::downloadVersionFiles(merged, versionId,
                [](int, int) {}, [this](QString l) { emit gameLog(l); }, &err)) {
            emit launchError(err); return;
        }
        // 微软令牌刷新
        Account acc = account;
        if (acc.type == AccountType::Microsoft && !acc.refreshToken.isEmpty()) {
            QString e;
            if (Auth::refreshMicrosoft(acc, &e)) {
                Settings::instance().accounts[s.currentAccount] = acc;
                Settings::instance().save();
            } else emit gameLog(QStringLiteral("令牌刷新失败: %1").arg(e));
        }
        // Java
        int major = merged.value("javaVersion").toObject().value("majorVersion").toInt(8);
        QString java = Java::ensureJava(major, [this](QString l) { emit gameLog(l); }, &err);
        if (java.isEmpty()) { emit launchError(err.isEmpty() ? QStringLiteral("未找到合适的 Java") : err); return; }

        QString workingDir = s.workingDir(versionId);
        QDir().mkpath(workingDir);
        QString natives = s.nativesDir(versionId);
        QString assetId = merged.value("assetIndex").toObject().value("id").toString();
        if (assetId.isEmpty()) assetId = merged.value("assets").toString();
        QString jarPath = s.versionsDir() + "/" + versionId + "/" + versionId + ".jar";

        // classpath
        QStringList cp;
        for (const auto &lv : merged.value("libraries").toArray()) {
            QJsonObject lib = lv.toObject();
            if (!rulesAllow(lib.value("rules"))) continue;
            QJsonObject art = lib.value("downloads").toObject().value("artifact").toObject();
            if (!art.isEmpty() && !art.value("path").toString().isEmpty())
                cp << s.librariesDir() + "/" + art.value("path").toString();
        }
        cp << jarPath;
        QString classpath = cp.join(QDir::listSeparator());

        QHash<QString, QString> m;
        m["version_name"] = versionId;
        m["version_type"] = merged.value("type").toString("release");
        m["game_directory"] = workingDir;
        m["assets_root"] = s.assetsDir();
        m["assets_index_name"] = assetId;
        m["auth_player_name"] = acc.name;
        m["auth_uuid"] = acc.uuid;
        m["auth_access_token"] = acc.accessToken.isEmpty() ? "0" : acc.accessToken;
        m["user_type"] = acc.userType;
        m["user_properties"] = acc.userProperties.isEmpty() ? "{}" : acc.userProperties;
        m["auth_xuid"] = acc.xuid;
        m["clientid"] = acc.clientId;
        m["natives_directory"] = natives;
        m["launcher_name"] = "places";
        m["launcher_version"] = "1.0";
        m["classpath"] = classpath;
        m["resolution_width"] = "854";
        m["resolution_height"] = "480";

        QStringList jvm;
        jvm << QStringLiteral("-Xmx%1M").arg(s.maxMemory)
            << QStringLiteral("-Xms%1M").arg(s.minMemory);
        // authlib-injector（外置登录）
        if (acc.type == AccountType::Yggdrasil && !acc.yggdrasilUrl.isEmpty()) {
            QString e;
            QString agent = Auth::ensureAuthlibInjector(acc.yggdrasilUrl, &e);
            if (!agent.isEmpty())
                jvm << QStringLiteral("-javaagent:%1=%2").arg(agent, acc.yggdrasilUrl);
            else emit gameLog(QStringLiteral("authlib-injector 获取失败: %1").arg(e));
        }
        if (!s.jvmArgs.trimmed().isEmpty())
            jvm << QProcess::splitCommand(s.jvmArgs);

        QJsonObject args = merged.value("arguments").toObject();
        if (args.contains("jvm")) {
            jvm << expandArgs(args.value("jvm"), m);
        } else {
            jvm << "-Djava.library.path=" + natives
                << "-Dminecraft.launcher.brand=places"
                << "-Dminecraft.launcher.version=1.0"
                << "-cp" << classpath;
        }
        QString mainClass = merged.value("mainClass").toString();
        QStringList game;
        if (args.contains("game")) {
            game << expandArgs(args.value("game"), m);
        } else {
            QString old = subst(merged.value("minecraftArguments").toString(), m);
            game << old.split(' ', Qt::SkipEmptyParts);
        }

        QStringList full;
        full << jvm << mainClass << game;
        emit gameLog(QStringLiteral("Java: %1").arg(java));
        emit gameLog(QStringLiteral("主类: %1").arg(mainClass));

        QMetaObject::invokeMethod(this, [this, java, full, workingDir]() {
            if (!m_proc) {
                m_proc = new QProcess(this);
                m_proc->setProcessChannelMode(QProcess::MergedChannels);
                connect(m_proc, &QProcess::readyReadStandardOutput, this, [this]() {
                    emit gameLog(QString::fromUtf8(m_proc->readAllStandardOutput()));
                });
                connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                        this, [this](int code, QProcess::ExitStatus) { emit gameExited(code); });
            }
            m_proc->setWorkingDirectory(workingDir);
            m_proc->setProgram(java);
            m_proc->setArguments(full);
            m_proc->start();
            if (m_proc->waitForStarted(15000)) emit gameStarted();
            else emit launchError(QStringLiteral("无法启动 Java 进程: %1").arg(m_proc->errorString()));
        }, Qt::QueuedConnection);
    });
}