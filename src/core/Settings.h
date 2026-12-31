#pragma once
#include <QString>
#include <QList>
#include <QJsonObject>
#include "Models.h"

// 全局配置与路径管理（单例）。配置以 JSON 持久化到应用数据目录。
class Settings {
public:
    static Settings &instance();

    void load();
    void save();

    // ---- 路径 ----
    QString dataDir() const;          // 启动器数据目录
    QString gameDir() const;          // .minecraft 根目录
    QString versionsDir() const;
    QString assetsDir() const;
    QString librariesDir() const;
    QString runtimesDir() const;      // 自动下载的 Java
    QString instancesRoot() const;    // 整合包实例根
    // 某版本实际运行目录（受版本隔离影响）
    QString workingDir(const QString &versionId) const;
    QString nativesDir(const QString &versionId) const;

    // ---- 配置项 ----
    QString gameDirOverride;
    QString javaPath;                 // 空=自动
    int maxMemory = 4096;             // MB
    int minMemory = 512;              // MB
    QString jvmArgs;                  // 附加 JVM 参数
    QString downloadSource = "official";   // official / bmclapi
    bool versionIsolation = true;
    QString msClientId;               // 微软 Azure 应用 Client ID
    QString skinUrl = "https://littleskin.cn/api/yggdrasil";
    int currentAccount = -1;
    QString currentVersion;
    bool closeLauncherOnLaunch = false;
    bool showSnapshots = false;

    QList<Account> accounts;

    // 下载源主机替换（BMCLAPI 镜像）
    QString mirrorUrl(const QString &url) const;

private:
    Settings() = default;
    QJsonObject m_json;
};