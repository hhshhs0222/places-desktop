#pragma once
#include <QString>
#include <functional>
#include "Models.h"

namespace Auth {
    QString offlineUuid(const QString &name);
    Account makeOffline(const QString &name);
    // 微软 Device Code 登录（阻塞，工作线程调用）。log 会回传验证码与登录网址。
    Account loginMicrosoft(const QString &clientId, std::function<void(QString)> log, QString *err);
    bool refreshMicrosoft(Account &acc, QString *err);
    Account loginYggdrasil(const QString &url, const QString &user, const QString &pass, QString *err);
    // 下载 authlib-injector.jar，返回本地路径。
    QString ensureAuthlibInjector(const QString &skinUrl, QString *err);
}