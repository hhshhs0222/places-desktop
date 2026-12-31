#include "Settings.h"
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QCryptographicHash>

Settings &Settings::instance() {
    static Settings s;
    static bool loaded = false;
    if (!loaded) { s.load(); loaded = true; }
    return s;
}

QString Settings::dataDir() const {
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (base.isEmpty()) base = QDir::homePath() + "/.local/share";
    return base + "/places-launcher";
}

QString Settings::gameDir() const {
    if (!gameDirOverride.isEmpty()) return gameDirOverride;
    return QDir::homePath() + "/.places/minecraft";
}

QString Settings::versionsDir() const { return gameDir() + "/versions"; }
QString Settings::assetsDir() const { return gameDir() + "/assets"; }
QString Settings::librariesDir() const { return gameDir() + "/libraries"; }
QString Settings::runtimesDir() const { return dataDir() + "/runtimes"; }
QString Settings::instancesRoot() const { return gameDir() + "/instances"; }

QString Settings::workingDir(const QString &versionId) const {
    if (versionIsolation) return versionsDir() + "/" + versionId;
    return gameDir();
}

QString Settings::nativesDir(const QString &versionId) const {
    return versionsDir() + "/" + versionId + "/natives";
}

QString Settings::mirrorUrl(const QString &url) const {
    if (downloadSource != "bmclapi") return url;
    QString u = url;
    u.replace("https://piston-meta.mojang.com", "https://bmclapi2.bangbang93.com");
    u.replace("https://piston-data.mojang.com", "https://bmclapi2.bangbang93.com");
    u.replace("https://launchermeta.mojang.com", "https://bmclapi2.bangbang93.com");
    u.replace("https://libraries.minecraft.net", "https://bmclapi2.bangbang93.com/maven");
    u.replace("https://resources.download.minecraft.net", "https://bmclapi2.bangbang93.com/assets");
    return u;
}

void Settings::load() {
    QFile f(dataDir() + "/config.json");
    if (f.open(QIODevice::ReadOnly)) {
        m_json = QJsonDocument::fromJson(f.readAll()).object();
        f.close();
    }
    gameDirOverride = m_json.value("gameDir").toString();
    javaPath = m_json.value("javaPath").toString();
    maxMemory = m_json.value("maxMemory").toInt(4096);
    minMemory = m_json.value("minMemory").toInt(512);
    jvmArgs = m_json.value("jvmArgs").toString();
    downloadSource = m_json.value("downloadSource").toString("official");
    versionIsolation = m_json.value("versionIsolation").toBool(true);
    msClientId = m_json.value("msClientId").toString();
    skinUrl = m_json.value("skinUrl").toString("https://littleskin.cn/api/yggdrasil");
    currentAccount = m_json.value("currentAccount").toInt(-1);
    currentVersion = m_json.value("currentVersion").toString();
    closeLauncherOnLaunch = m_json.value("closeLauncherOnLaunch").toBool(false);
    showSnapshots = m_json.value("showSnapshots").toBool(false);

    accounts.clear();
    for (const auto &v : m_json.value("accounts").toArray())
        accounts.append(Account::fromJson(v.toObject()));
    if (currentAccount >= accounts.size()) currentAccount = accounts.isEmpty() ? -1 : 0;
}

void Settings::save() {
    QJsonObject o;
    o["gameDir"] = gameDirOverride;
    o["javaPath"] = javaPath;
    o["maxMemory"] = maxMemory;
    o["minMemory"] = minMemory;
    o["jvmArgs"] = jvmArgs;
    o["downloadSource"] = downloadSource;
    o["versionIsolation"] = versionIsolation;
    o["msClientId"] = msClientId;
    o["skinUrl"] = skinUrl;
    o["currentAccount"] = currentAccount;
    o["currentVersion"] = currentVersion;
    o["closeLauncherOnLaunch"] = closeLauncherOnLaunch;
    o["showSnapshots"] = showSnapshots;
    QJsonArray arr;
    for (const auto &a : accounts) arr.append(a.toJson());
    o["accounts"] = arr;
    m_json = o;

    QDir().mkpath(dataDir());
    QFile f(dataDir() + "/config.json");
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
        f.close();
    }
}

// ---- Account 序列化 ----
QJsonObject Account::toJson() const {
    QJsonObject o;
    o["type"] = (int)type;
    o["name"] = name;
    o["uuid"] = uuid;
    o["accessToken"] = accessToken;
    o["refreshToken"] = refreshToken;
    o["xuid"] = xuid;
    o["clientId"] = clientId;
    o["userType"] = userType;
    o["yggdrasilUrl"] = yggdrasilUrl;
    o["userProperties"] = userProperties;
    return o;
}

Account Account::fromJson(const QJsonObject &o) {
    Account a;
    a.type = (AccountType)o.value("type").toInt(0);
    a.name = o.value("name").toString();
    a.uuid = o.value("uuid").toString();
    a.accessToken = o.value("accessToken").toString();
    a.refreshToken = o.value("refreshToken").toString();
    a.xuid = o.value("xuid").toString();
    a.clientId = o.value("clientId").toString();
    a.userType = o.value("userType").toString("mojang");
    a.yggdrasilUrl = o.value("yggdrasilUrl").toString();
    a.userProperties = o.value("userProperties").toString();
    return a;
}