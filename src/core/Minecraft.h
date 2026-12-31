#pragma once
#include <QObject>
#include <QJsonObject>
#include <QProcess>
#include "Models.h"
#include "Net.h"

// Minecraft 启动核心：版本清单、解析(含 inheritsFrom 合并)、依赖下载、参数拼装、拉起 Java。
class Minecraft : public QObject {
    Q_OBJECT
public:
    explicit Minecraft(QObject *parent = nullptr);

    void fetchManifest();                       // 异步拉取官方版本清单
    QList<VersionEntry> installedVersions() const;
    void installVersion(const QString &id, const QString &url);  // 下载并安装
    void launch(const QString &versionId, const Account &acc);   // 真实启动
    void stopGame();
    bool isRunning() const { return m_proc && m_proc->state() != QProcess::NotRunning; }

signals:
    void manifestReady(const QList<VersionEntry> &versions);
    void manifestError(const QString &err);
    void installProgress(int doneFiles, int totalFiles);
    void installLog(const QString &line);
    void installFinished(bool ok, const QString &err);
    void gameLog(const QString &line);
    void gameStarted();
    void gameExited(int code);
    void launchError(const QString &err);

private:
    QProcess *m_proc = nullptr;
};

// 供整合包模块复用的安装辅助（在工作线程内同步执行）。
namespace MC {
    // 确保某原版版本完整安装（同步，可在 QtConcurrent 线程调用）。
    bool ensureVanilla(const QString &id, const QString &url,
                       std::function<void(int, int)> progress,
                       std::function<void(QString)> log, QString *err);
    // 解析并合并版本 JSON（含 inheritsFrom），返回合并后的对象。
    QJsonObject resolveVersionJson(const QString &id, QString *err);
    // 由合并 JSON 生成下载清单并下载（同步）。
    bool downloadVersionFiles(const QJsonObject &merged, const QString &id,
                              std::function<void(int, int)> progress,
                              std::function<void(QString)> log, QString *err);
    QString manifestUrlFor(const QString &id);   // 从缓存清单查 url
    void cacheManifest(const QJsonObject &manifest);
    // 并发下载（同步，工作线程调用），供整合包模块复用。
    bool parallelDownload(const QList<DownloadItem> &items,
                          std::function<void(int, int)> progress,
                          std::function<void(QString)> log);
}