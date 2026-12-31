#include "Net.h"
#include "Settings.h"
#include <QNetworkRequest>
#include <QEventLoop>
#include <QTimer>
#include <QDir>
#include <QFileInfo>
#include <QCryptographicHash>
#include <QHash>
#include <QSslError>
#include <QUrl>
#include <QVariant>

namespace {

struct Ctx {
    DownloadItem item;
    QFile *file = nullptr;
    QString tmpPath;
    int attempt = 0;
    qint64 got = 0;
};

QString toggleMirror(const QString &url) {
    QString u = url;
    if (u.contains("bmclapi2.bangbang93.com")) {
        u.replace("https://bmclapi2.bangbang93.com/maven", "https://libraries.minecraft.net");
        u.replace("https://bmclapi2.bangbang93.com/assets", "https://resources.download.minecraft.net");
        u.replace("https://bmclapi2.bangbang93.com", "https://piston-meta.mojang.com");
        return u;
    }
    return Settings::instance().mirrorUrl(url);
}

QNetworkRequest makeRequest(const QString &url) {
    QNetworkRequest req((QUrl(url)));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader, "places-launcher/1.0");
    req.setTransferTimeout(60000);
    return req;
}

} // anon

Downloader::Downloader(QObject *parent) : QObject(parent) {
    m_nam = new QNetworkAccessManager(this);
}

void Downloader::start() {
    m_timer.start();
    if (m_totalFiles == 0) { emit finished(true, QString()); return; }
    startNext();
}

void Downloader::cancel() {
    m_cancelled = true;
    for (auto *r : m_nam->findChildren<QNetworkReply *>()) r->abort();
}

void Downloader::startNext() {
    if (m_cancelled) return;
    while (m_active < m_concurrency && !m_pending.isEmpty()) {
        DownloadItem it = m_pending.dequeue();
        // 已存在且校验通过则跳过
        if (!it.sha1.isEmpty() && QFile::exists(it.path)) {
            QFile f(it.path);
            if (f.open(QIODevice::ReadOnly)) {
                QString h = QString(QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha1).toHex());
                f.close();
                if (h == it.sha1) {
                    m_doneFiles++;
                    emit progress(m_received, m_totalBytes, m_doneFiles, m_totalFiles);
                    continue;
                }
            }
        }
        beginItem(it, 0);
    }
    if (m_active == 0 && m_pending.isEmpty()) {
        emit finished(!m_failed, m_error);
    }
}

void Downloader::beginItem(const DownloadItem &it, int attempt) {
    m_active++;
    QString url = (attempt == 0) ? Settings::instance().mirrorUrl(it.url) : toggleMirror(it.url);
    QDir().mkpath(QFileInfo(it.path).absolutePath());
    Ctx *ctx = new Ctx;
    ctx->item = it;
    ctx->attempt = attempt;
    ctx->tmpPath = it.path + ".part";
    ctx->file = new QFile(ctx->tmpPath);
    if (!ctx->file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        emit log(QStringLiteral("无法写入: %1").arg(it.path));
        ctx->file->deleteLater(); delete ctx;
        m_active--; m_failed = true; m_error = QStringLiteral("写入失败: %1").arg(it.path);
        startNext();
        return;
    }
    QNetworkReply *reply = m_nam->get(makeRequest(url));
    reply->setProperty("ctx", QVariant::fromValue((void *)ctx));
    connect(reply, &QNetworkReply::sslErrors, reply, [reply](const QList<QSslError> &) {
        reply->ignoreSslErrors();
    });
    connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
        Ctx *c = (Ctx *)reply->property("ctx").value<void *>();
        if (!c) return;
        QByteArray data = reply->readAll();
        c->file->write(data);
        c->got += data.size();
        m_received += data.size();
        if (m_timer.elapsed() > 120) {
            m_timer.restart();
            emit progress(m_received, m_totalBytes, m_doneFiles, m_totalFiles);
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        Ctx *c = (Ctx *)reply->property("ctx").value<void *>();
        reply->deleteLater();
        if (!c) { m_active--; startNext(); return; }
        c->file->write(reply->readAll());
        c->file->close();
        bool ok = (reply->error() == QNetworkReply::NoError) && !m_cancelled;
        if (ok && !c->item.sha1.isEmpty()) {
            QFile f(c->tmpPath);
            if (f.open(QIODevice::ReadOnly)) {
                QString h = QString(QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha1).toHex());
                f.close();
                ok = (h == c->item.sha1);
            } else ok = false;
        }
        if (ok) {
            QFile::remove(c->item.path);
            QFile::rename(c->tmpPath, c->item.path);
            m_doneFiles++;
        } else {
            QFile::remove(c->tmpPath);
            if (c->attempt < 2 && !m_cancelled) {
                DownloadItem it = c->item;
                int nextAttempt = c->attempt + 1;
                c->file->deleteLater(); delete c;
                m_active--;
                beginItem(it, nextAttempt);
                return;
            }
            m_failed = true;
            if (m_error.isEmpty())
                m_error = QStringLiteral("下载失败: %1 (%2)").arg(c->item.url, reply->errorString());
            emit log(m_error);
        }
        c->file->deleteLater(); delete c;
        m_active--;
        emit progress(m_received, m_totalBytes, m_doneFiles, m_totalFiles);
        startNext();
    });
}

// ---------------- 同步 HTTP ----------------
namespace Net {

static QByteArray doSync(QNetworkReply *reply, bool *ok, int timeoutMs) {
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timer, &QTimer::timeout, &loop, [&]() { reply->abort(); loop.quit(); });
    QObject::connect(reply, &QNetworkReply::sslErrors, reply, [reply](const QList<QSslError> &) {
        reply->ignoreSslErrors();
    });
    timer.start(timeoutMs);
    loop.exec();
    QByteArray data = reply->readAll();
    bool good = (reply->error() == QNetworkReply::NoError);
    if (ok) *ok = good;
    reply->deleteLater();
    return data;
}

QByteArray getSync(const QString &url, bool *ok, int timeoutMs) {
    QNetworkAccessManager nam;
    QNetworkReply *reply = nam.get(makeRequest(url));
    return doSync(reply, ok, timeoutMs);
}

QByteArray postSync(const QString &url, const QByteArray &body,
                    const QList<QPair<QString, QString>> &headers, bool *ok, int timeoutMs) {
    QNetworkAccessManager nam;
    QNetworkRequest req = makeRequest(url);
    for (const auto &h : headers) req.setRawHeader(h.first.toUtf8(), h.second.toUtf8());
    if (!req.hasRawHeader("Content-Type"))
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply *reply = nam.post(req, body);
    return doSync(reply, ok, timeoutMs);
}

} // namespace Net