#include "Auth.h"
#include "Settings.h"
#include "Net.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QUrlQuery>
#include <QCryptographicHash>
#include <QThread>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkRequest>
#include <QEventLoop>
#include <QTimer>
#include <QElapsedTimer>

namespace Auth {

QString offlineUuid(const QString &name) {
    QByteArray md5 = QCryptographicHash::hash(("OfflinePlayer:" + name).toUtf8(), QCryptographicHash::Md5);
    md5[6] = (md5[6] & 0x0f) | 0x30;   // version 3
    md5[8] = (md5[8] & 0x3f) | 0x80;   // variant
    return QString(md5.toHex());
}

Account makeOffline(const QString &name) {
    Account a;
    a.type = AccountType::Offline;
    a.name = name;
    a.uuid = offlineUuid(name);
    a.accessToken = "0";
    a.userType = "mojang";
    return a;
}

static QByteArray postForm(const QString &url, const QUrlQuery &form, bool *ok) {
    return Net::postSync(url, form.toString(QUrl::FullyEncoded).toUtf8(),
                         {{"Content-Type", "application/x-www-form-urlencoded"}}, ok, 30000);
}

static QByteArray postJson(const QString &url, const QJsonObject &body, bool *ok) {
    return Net::postSync(url, QJsonDocument(body).toJson(QJsonDocument::Compact),
                         {{"Content-Type", "application/json"}, {"Accept", "application/json"}}, ok, 30000);
}

// 由 MSA 令牌换取 Minecraft 账号
static bool msaToAccount(const QString &msaAccess, const QString &msaRefresh,
                         const QString &clientId, Account &out, QString *err) {
    bool ok = false;
    // Xbox Live
    QJsonObject xblBody{
        {"Properties", QJsonObject{{"AuthMethod", "RPS"}, {"SiteName", "user.auth.xboxlive.com"},
                                    {"RpsTicket", "d=" + msaAccess}}},
        {"RelyingParty", "http://auth.xboxlive.com"}, {"TokenType", "JWT"}};
    QByteArray xblRaw = postJson("https://user.auth.xboxlive.com/user/authenticate", xblBody, &ok);
    if (!ok) { if (err) *err = "Xbox Live 认证失败"; return false; }
    QJsonObject xbl = QJsonDocument::fromJson(xblRaw).object();
    QString xblToken = xbl.value("Token").toString();
    QString uhs = xbl.value("DisplayClaims").toObject().value("xui").toArray()
                     .at(0).toObject().value("uhs").toString();
    // XSTS
    QJsonObject xstsBody{
        {"Properties", QJsonObject{{"SandboxId", "RETAIL"}, {"UserTokens", QJsonArray{xblToken}}}},
        {"RelyingParty", "rp://api.minecraftservices.com/"}, {"TokenType", "JWT"}};
    QByteArray xstsRaw = postJson("https://xsts.auth.xboxlive.com/xsts/authorize", xstsBody, &ok);
    QJsonObject xsts = QJsonDocument::fromJson(xstsRaw).object();
    if (!ok || xsts.contains("XErr")) {
        qint64 xerr = xsts.value("XErr").toInteger();
        if (xerr == 2148916233) { if (err) *err = "该微软账号没有 Xbox 档案，请先创建"; return false; }
        if (xerr == 2148916238) { if (err) *err = "该账号为未成年人账号，需加入家庭组"; return false; }
        if (err) *err = "XSTS 认证失败"; return false;
    }
    QString xstsToken = xsts.value("Token").toString();
    // Minecraft 登录
    QJsonObject mcBody{{"identityToken", "XBL3.0 x=" + uhs + ";" + xstsToken}};
    QByteArray mcRaw = postJson("https://api.minecraftservices.com/authentication/login_with_xbox", mcBody, &ok);
    if (!ok) { if (err) *err = "Minecraft 服务登录失败"; return false; }
    QString mcToken = QJsonDocument::fromJson(mcRaw).object().value("access_token").toString();
    // 档案（需携带 Minecraft 令牌）
    QNetworkAccessManager nam;
    QNetworkRequest req((QUrl("https://api.minecraftservices.com/minecraft/profile")));
    req.setRawHeader("Authorization", ("Bearer " + mcToken).toUtf8());
    QNetworkReply *reply = nam.get(req);
    QEventLoop loop; QTimer timer; timer.setSingleShot(true);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timer, &QTimer::timeout, &loop, [&]() { reply->abort(); loop.quit(); });
    timer.start(30000); loop.exec();
    QByteArray profileData = reply->readAll();
    bool profOk = (reply->error() == QNetworkReply::NoError);
    reply->deleteLater();
    if (!profOk) { if (err) *err = "该微软账号未购买 Minecraft Java 版"; return false; }
    QJsonObject profile = QJsonDocument::fromJson(profileData).object();
    out.type = AccountType::Microsoft;
    out.name = profile.value("name").toString();
    out.uuid = profile.value("id").toString();
    out.accessToken = mcToken;
    out.refreshToken = msaRefresh;
    out.clientId = clientId;
    out.userType = "msa";
    out.xuid = uhs;
    return true;
}

Account loginMicrosoft(const QString &clientId, std::function<void(QString)> log, QString *err) {
    Account result;
    if (clientId.trimmed().isEmpty()) {
        if (err) *err = "未配置微软 Client ID，请在设置中填写（README 有关注册教程）";
        return result;
    }
    bool ok = false;
    QUrlQuery dcForm;
    dcForm.addQueryItem("client_id", clientId);
    dcForm.addQueryItem("scope", "XboxLive.signin offline_access");
    QByteArray dcRaw = postForm("https://login.microsoftonline.com/consumers/oauth2/v2.0/devicecode", dcForm, &ok);
    if (!ok) { if (err) *err = "无法发起微软设备登录，请检查 Client ID 与网络"; return result; }
    QJsonObject dc = QJsonDocument::fromJson(dcRaw).object();
    QString deviceCode = dc.value("device_code").toString();
    QString userCode = dc.value("user_code").toString();
    QString verifyUri = dc.value("verification_uri").toString();
    int interval = qMax(1, dc.value("interval").toInt(5));
    int expiresIn = dc.value("expires_in").toInt(900);
    if (log) log(QStringLiteral("请在浏览器打开 %1 ，输入代码：%2").arg(verifyUri, userCode));

    QString msaAccess, msaRefresh;
    QElapsedTimer timer; timer.start();
    while (timer.elapsed() < expiresIn * 1000LL) {
        QThread::msleep(interval * 1000);
        QUrlQuery tokForm;
        tokForm.addQueryItem("grant_type", "urn:ietf:params:oauth:grant-type:device_code");
        tokForm.addQueryItem("client_id", clientId);
        tokForm.addQueryItem("device_code", deviceCode);
        QByteArray tokRaw = postForm("https://login.microsoftonline.com/consumers/oauth2/v2.0/token", tokForm, &ok);
        QJsonObject tok = QJsonDocument::fromJson(tokRaw).object();
        if (tok.contains("access_token")) {
            msaAccess = tok.value("access_token").toString();
            msaRefresh = tok.value("refresh_token").toString();
            break;
        }
        QString e = tok.value("error").toString();
        if (e == "authorization_pending") continue;
        if (e == "slow_down") { interval += 2; continue; }
        if (e == "expired_token") { if (err) *err = "验证码已过期，请重试"; return result; }
        if (e == "authorization_declined") { if (err) *err = "用户拒绝了授权"; return result; }
        if (err) *err = "微软登录失败: " + e;
        return result;
    }
    if (msaAccess.isEmpty()) { if (err) *err = "登录超时"; return result; }
    if (!msaToAccount(msaAccess, msaRefresh, clientId, result, err)) return Account();
    return result;
}

bool refreshMicrosoft(Account &acc, QString *err) {
    if (acc.refreshToken.isEmpty() || acc.clientId.isEmpty()) { if (err) *err = "无刷新令牌"; return false; }
    bool ok = false;
    QUrlQuery form;
    form.addQueryItem("grant_type", "refresh_token");
    form.addQueryItem("client_id", acc.clientId);
    form.addQueryItem("refresh_token", acc.refreshToken);
    form.addQueryItem("scope", "XboxLive.signin offline_access");
    QByteArray raw = postForm("https://login.microsoftonline.com/consumers/oauth2/v2.0/token", form, &ok);
    if (!ok) { if (err) *err = "刷新令牌失败"; return false; }
    QJsonObject tok = QJsonDocument::fromJson(raw).object();
    QString access = tok.value("access_token").toString();
    QString refresh = tok.value("refresh_token").toString(acc.refreshToken);
    if (access.isEmpty()) { if (err) *err = "刷新返回为空"; return false; }
    Account updated;
    if (!msaToAccount(access, refresh, acc.clientId, updated, err)) return false;
    acc = updated;
    return true;
}

Account loginYggdrasil(const QString &url, const QString &user, const QString &pass, QString *err) {
    Account result;
    QString base = url;
    while (base.endsWith('/')) base.chop(1);
    QJsonObject body{
        {"agent", QJsonObject{{"name", "Minecraft"}, {"version", 1}}},
        {"username", user}, {"password", pass}, {"requestUser", true}};
    bool ok = false;
    QByteArray raw = postJson(base + "/authserver/authenticate", body, &ok);
    if (!ok) { if (err) *err = "皮肤站登录失败，请检查地址/账号/密码"; return result; }
    QJsonObject o = QJsonDocument::fromJson(raw).object();
    if (o.contains("error")) { if (err) *err = o.value("errorMessage").toString(); return result; }
    QJsonObject profile = o.value("selectedProfile").toObject();
    result.type = AccountType::Yggdrasil;
    result.name = profile.value("name").toString();
    result.uuid = profile.value("id").toString();
    result.accessToken = o.value("accessToken").toString();
    result.yggdrasilUrl = base;
    result.userType = "mojang";
    QJsonArray props = o.value("user").toObject().value("properties").toArray();
    result.userProperties = QString::fromUtf8(QJsonDocument(props).toJson(QJsonDocument::Compact));
    return result;
}

QString ensureAuthlibInjector(const QString &skinUrl, QString *err) {
    Settings &s = Settings::instance();
    QString dest = s.dataDir() + "/authlib-injector.jar";
    if (QFile::exists(dest) && QFileInfo(dest).size() > 100000) return dest;
    QDir().mkpath(s.dataDir());
    QString base = skinUrl;
    while (base.endsWith('/')) base.chop(1);
    QStringList urls{base + "/authlib-injector/download",
                     "https://github.com/yushijinhun/authlib-injector/releases/latest/download/authlib-injector.jar"};
    for (const auto &u : urls) {
        bool ok = false;
        QByteArray data = Net::getSync(u, &ok, 120000);
        if (ok && data.size() > 100000) {
            QFile f(dest);
            if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                f.write(data); f.close();
                return dest;
            }
        }
    }
    if (err) *err = "无法下载 authlib-injector";
    return QString();
}

} // namespace Auth