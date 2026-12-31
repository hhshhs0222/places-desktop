#include "Modrinth.h"
#include "Settings.h"
#include "Minecraft.h"
#include "Net.h"
#include "Zip.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QUrlQuery>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

namespace Modrinth {

static void fetchManifestSync() {
    Settings &s = Settings::instance();
    if (!MC::manifestUrlFor("1.20.1").isEmpty()) return;   // 已缓存
    QString url = "https://piston-meta.mojang.com/mc/game/version_manifest_v2.json";
    bool ok = false;
    QByteArray data = Net::getSync(s.mirrorUrl(url), &ok);
    if (!ok) data = Net::getSync(url, &ok);
    if (ok) MC::cacheManifest(QJsonDocument::fromJson(data).object());
}

QString sanitizeName(const QString &name) {
    QString n = name;
    n.replace(QRegularExpression("[\\\\/:*?\"<>|]"), "_");
    n = n.trimmed();
    if (n.isEmpty()) n = "instance";
    Settings &s = Settings::instance();
    QString base = n; int i = 1;
    while (QFile::exists(s.versionsDir() + "/" + n)) n = base + "_" + QString::number(i++);
    return n;
}

QList<SearchHit> search(const QString &query, QString *err) {
    QUrlQuery q;
    q.addQueryItem("query", query);
    q.addQueryItem("limit", "24");
    q.addQueryItem("facets", "[[\"project_type:modpack\"]]");
    QString url = "https://api.modrinth.com/v2/search?" + q.toString(QUrl::FullyEncoded);
    bool ok = false;
    QByteArray data = Net::getSync(url, &ok, 30000);
    QList<SearchHit> hits;
    if (!ok) { if (err) *err = "Modrinth 搜索失败，请检查网络"; return hits; }
    QJsonObject root = QJsonDocument::fromJson(data).object();
    for (const auto &hv : root.value("hits").toArray()) {
        QJsonObject o = hv.toObject();
        SearchHit h;
        h.projectId = o.value("project_id").toString();
        h.title = o.value("title").toString();
        h.description = o.value("description").toString();
        h.iconUrl = o.value("icon_url").toString();
        h.downloads = o.value("downloads").toInteger();
        for (const auto &v : o.value("versions").toArray()) h.gameVersions << v.toString();
        hits.append(h);
    }
    return hits;
}

bool installLoaderProfile(const QString &instanceId, const QString &gameVersion,
                          const QString &loaderType, const QString &loaderVersion, QString *err) {
    QString metaUrl;
    if (loaderType == "fabric-loader")
        metaUrl = QStringLiteral("https://meta.fabricmc.net/v2/versions/loader/%1/%2/profile/json")
                      .arg(gameVersion, loaderVersion);
    else if (loaderType == "quilt-loader")
        metaUrl = QStringLiteral("https://meta.quiltmc.org/v3/versions/loader/%1/%2/profile/json")
                      .arg(gameVersion, loaderVersion);
    else { if (err) *err = "暂不支持自动安装 " + loaderType + "（Forge 需手动安装）"; return false; }

    bool ok = false;
    QByteArray data = Net::getSync(metaUrl, &ok, 30000);
    if (!ok) { if (err) *err = "获取加载器配置失败: " + loaderType; return false; }
    QJsonObject profile = QJsonDocument::fromJson(data).object();
    profile["id"] = instanceId;
    Settings &s = Settings::instance();
    QString dir = s.versionsDir() + "/" + instanceId;
    QDir().mkpath(dir);
    QFile f(dir + "/" + instanceId + ".json");
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) { if (err) *err = "写入实例配置失败"; return false; }
    f.write(QJsonDocument(profile).toJson()); f.close();
    // 下载加载器依赖
    QJsonObject merged = MC::resolveVersionJson(instanceId, err);
    if (merged.isEmpty()) return false;
    return MC::downloadVersionFiles(merged, instanceId, [](int, int) {}, [](QString) {}, err);
}

static bool installMrpackInternal(const QString &mrpackPath, const QString &nameHint,
                                  Progress progress, Log log, QString *err) {
    fetchManifestSync();
    bool ok = false;
    QByteArray indexRaw = Zip::readEntry(mrpackPath, "modrinth.index.json", &ok);
    if (!ok) { if (err) *err = "不是有效的 Modrinth 整合包（缺少 modrinth.index.json）"; return false; }
    QJsonObject index = QJsonDocument::fromJson(indexRaw).object();
    QString name = nameHint.isEmpty() ? index.value("name").toString("modpack") : nameHint;
    QString instanceId = sanitizeName(name);
    QJsonObject deps = index.value("dependencies").toObject();
    QString mcVer = deps.value("minecraft").toString();
    if (mcVer.isEmpty()) { if (err) *err = "整合包未声明 Minecraft 版本"; return false; }
    if (log) log(QStringLiteral("创建实例 %1（Minecraft %2）...").arg(instanceId, mcVer));

    Settings &s = Settings::instance();
    // 安装原版基础
    if (!MC::ensureVanilla(mcVer, "", progress, log, err)) return false;
    // 加载器
    QString loaderType, loaderVer;
    for (const char *key : {"fabric-loader", "quilt-loader", "forge", "neoforge"}) {
        if (deps.contains(key)) { loaderType = key; loaderVer = deps.value(key).toString(); break; }
    }
    if (!loaderType.isEmpty()) {
        if (loaderType == "fabric-loader" || loaderType == "quilt-loader") {
            if (!installLoaderProfile(instanceId, mcVer, loaderType, loaderVer, err)) return false;
        } else {
            // Forge/NeoForge：复制原版配置作为实例，模组文件仍导入，但需用户手动装加载器
            QString src = s.versionsDir() + "/" + mcVer + "/" + mcVer + ".json";
            QString dstDir = s.versionsDir() + "/" + instanceId;
            QDir().mkpath(dstDir);
            QFile::copy(src, dstDir + "/" + instanceId + ".json");
            if (log) log(QStringLiteral("注意：%1 整合包需手动安装对应加载器，模组文件已导入").arg(loaderType));
        }
    } else {
        // 无加载器：以原版作为实例
        QString dstDir = s.versionsDir() + "/" + instanceId;
        QDir().mkpath(dstDir);
        QFile::copy(s.versionsDir() + "/" + mcVer + "/" + mcVer + ".json",
                    dstDir + "/" + instanceId + ".json");
    }

    QString workingDir = s.workingDir(instanceId);
    QDir().mkpath(workingDir);
    // 下载文件
    QList<DownloadItem> items;
    for (const auto &fv : index.value("files").toArray()) {
        QJsonObject f = fv.toObject();
        QJsonObject env = f.value("env").toObject();
        if (env.value("client").toString() == "unsupported") continue;
        QString path = f.value("path").toString();
        QJsonArray dls = f.value("downloads").toArray();
        if (dls.isEmpty()) continue;
        QString sha1 = f.value("hashes").toObject().value("sha1").toString();
        items.append({dls.at(0).toString(), workingDir + "/" + path, sha1,
                      f.value("fileSize").toInteger()});
    }
    if (log) log(QStringLiteral("下载 %1 个模组/资源文件 ...").arg(items.size()));
    if (!MC::parallelDownload(items, progress, log)) {
        if (err) *err = "部分整合包文件下载失败";
        return false;
    }
    // 覆盖文件
    Zip::extractZip(mrpackPath, workingDir, "overrides/");
    Zip::extractZip(mrpackPath, workingDir, "client-overrides/");
    s.currentVersion = instanceId;
    s.save();
    if (log) log(QStringLiteral("整合包 %1 安装完成").arg(instanceId));
    return true;
}

bool installMrpack(const QString &mrpackPath, const QString &instanceName,
                   Progress progress, Log log, QString *err) {
    return installMrpackInternal(mrpackPath, instanceName, progress, log, err);
}

bool installProject(const QString &projectId, Progress progress, Log log, QString *err) {
    bool ok = false;
    QByteArray data = Net::getSync("https://api.modrinth.com/v2/project/" + projectId + "/version", &ok, 30000);
    if (!ok) { if (err) *err = "获取整合包版本失败"; return false; }
    QJsonArray versions = QJsonDocument::fromJson(data).array();
    QString fileUrl, fileName;
    for (const auto &vv : versions) {
        QJsonObject v = vv.toObject();
        for (const auto &fv : v.value("files").toArray()) {
            QJsonObject f = fv.toObject();
            if (f.value("filename").toString().endsWith(".mrpack")) {
                fileUrl = f.value("url").toString();
                fileName = f.value("filename").toString();
                break;
            }
        }
        if (!fileUrl.isEmpty()) break;
    }
    if (fileUrl.isEmpty()) { if (err) *err = "该项目没有可用的 .mrpack 文件"; return false; }
    if (log) log(QStringLiteral("下载整合包 %1 ...").arg(fileName));
    QByteArray pkg = Net::getSync(fileUrl, &ok, 300000);
    if (!ok) { if (err) *err = "整合包下载失败"; return false; }
    Settings &s = Settings::instance();
    QString tmp = s.dataDir() + "/tmp/" + fileName;
    QDir().mkpath(QFileInfo(tmp).absolutePath());
    QFile f(tmp);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) { if (err) *err = "写入临时文件失败"; return false; }
    f.write(pkg); f.close();
    bool r = installMrpackInternal(tmp, QString(), progress, log, err);
    QFile::remove(tmp);
    return r;
}

bool importLocalZip(const QString &zipPath, const QString &instanceName,
                    Progress progress, Log log, QString *err) {
    QStringList entries = Zip::listZip(zipPath);
    if (entries.contains("modrinth.index.json"))
        return installMrpackInternal(zipPath, instanceName, progress, log, err);
    // CurseForge 或普通游戏目录压缩包
    fetchManifestSync();
    QString instanceId = sanitizeName(instanceName.isEmpty() ? QFileInfo(zipPath).baseName() : instanceName);
    Settings &s = Settings::instance();
    QString workingDir = s.versionsDir() + "/" + instanceId;
    QDir().mkpath(workingDir);
    if (entries.contains("manifest.json")) {
        QByteArray mf = Zip::readEntry(zipPath, "manifest.json");
        QJsonObject manifest = QJsonDocument::fromJson(mf).object();
        QString mcVer = manifest.value("minecraft").toObject().value("version").toString();
        if (!mcVer.isEmpty()) MC::ensureVanilla(mcVer, "", progress, log, err);
        Zip::extractZip(zipPath, workingDir, "overrides/");
        if (log) log(QStringLiteral("CurseForge 整合包：已导入覆盖文件，模组需在启动器内另行下载（CurseForge API 需密钥）"));
        // 以原版配置建立实例
        if (!mcVer.isEmpty())
            QFile::copy(s.versionsDir() + "/" + mcVer + "/" + mcVer + ".json",
                        workingDir + "/" + instanceId + ".json");
    } else {
        Zip::extractZip(zipPath, workingDir);
        if (log) log(QStringLiteral("已解压压缩包到实例目录（请确保其中含版本 JSON 或自行配置）"));
    }
    s.currentVersion = instanceId;
    s.save();
    return true;
}

} // namespace Modrinth