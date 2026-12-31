#pragma once
#include <QObject>
#include <QString>
#include <QList>
#include <QQueue>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QFile>
#include <QElapsedTimer>

struct DownloadItem {
    QString url;
    QString path;     // 保存到的完整路径
    QString sha1;     // 可选校验
    qint64 size = 0;  // 可选大小提示
};

// 多文件并发下载器，带 SHA1 校验、镜像回退、聚合进度。
class Downloader : public QObject {
    Q_OBJECT
public:
    explicit Downloader(QObject *parent = nullptr);
    void setConcurrency(int n) { m_concurrency = qMax(1, n); }
    void add(const DownloadItem &it) { m_pending.enqueue(it); m_totalFiles++; m_totalBytes += it.size; }
    void add(const QList<DownloadItem> &items) { for (auto &it : items) add(it); }
    int totalFiles() const { return m_totalFiles; }
    void start();
    void cancel();

signals:
    void progress(qint64 received, qint64 totalBytes, int doneFiles, int totalFiles);
    void log(const QString &line);
    void finished(bool allOk, const QString &error);

private:
    void startNext();
    void beginItem(const DownloadItem &it, int attempt);

    QNetworkAccessManager *m_nam;
    QQueue<DownloadItem> m_pending;
    int m_concurrency = 16;
    int m_active = 0;
    int m_doneFiles = 0;
    int m_totalFiles = 0;
    qint64 m_received = 0;
    qint64 m_totalBytes = 0;
    bool m_cancelled = false;
    bool m_failed = false;
    QString m_error;
    QElapsedTimer m_timer;
};

// 同步 HTTP 辅助（须在带事件循环的线程内调用，如 QtConcurrent 工作线程）。
namespace Net {
    QByteArray getSync(const QString &url, bool *ok = nullptr, int timeoutMs = 30000);
    QByteArray postSync(const QString &url, const QByteArray &body,
                        const QList<QPair<QString, QString>> &headers = {},
                        bool *ok = nullptr, int timeoutMs = 30000);
}