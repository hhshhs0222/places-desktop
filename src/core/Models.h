#pragma once
#include <QString>
#include <QList>
#include <QJsonObject>

// 账号类型
enum class AccountType { Offline, Microsoft, Yggdrasil };

struct Account {
    AccountType type = AccountType::Offline;
    QString name;          // 玩家名
    QString uuid;          // 无横线 UUID
    QString accessToken;
    QString refreshToken;  // 微软刷新令牌
    QString xuid;
    QString clientId;
    QString userType = "mojang";   // mojang / msa
    QString yggdrasilUrl;          // 第三方皮肤站 API 根
    QString userProperties;        // authlib-injector 用户属性(JSON)
    bool valid = true;

    QString typeName() const {
        switch (type) {
            case AccountType::Microsoft: return QStringLiteral("微软正版");
            case AccountType::Yggdrasil: return QStringLiteral("外置登录");
            default: return QStringLiteral("离线账号");
        }
    }
    QJsonObject toJson() const;
    static Account fromJson(const QJsonObject &o);
};

// 已安装/可下载版本条目
struct VersionEntry {
    QString id;
    QString type;       // release / snapshot / old_beta ...
    QString url;        // 版本 JSON 地址（可下载时）
    QString releaseTime;
    bool installed = false;
    QString inheritsFrom;
};

struct JavaInfo {
    QString path;       // java 可执行文件完整路径
    QString version;    // 原始版本字符串
    int major = 0;      // 8 / 17 / 21 ...
    bool valid = false;
};