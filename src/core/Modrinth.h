#pragma once
#include <QString>
#include <QList>
#include <QStringList>
#include <functional>

namespace Modrinth {

struct SearchHit {
    QString projectId;
    QString title;
    QString description;
    QString iconUrl;
    qint64 downloads = 0;
    QStringList gameVersions;
};

using Progress = std::function<void(int, int)>;
using Log = std::function<void(QString)>;

QList<SearchHit> search(const QString &query, QString *err);   // 同步，工作线程
bool installProject(const QString &projectId, Progress progress, Log log, QString *err);
bool installMrpack(const QString &mrpackPath, const QString &instanceName,
                   Progress progress, Log log, QString *err);
bool importLocalZip(const QString &zipPath, const QString &instanceName,
                    Progress progress, Log log, QString *err);
// 安装 Fabric/Quilt 加载器配置到指定实例版本（同步）。
bool installLoaderProfile(const QString &instanceId, const QString &gameVersion,
                          const QString &loaderType, const QString &loaderVersion, QString *err);
QString sanitizeName(const QString &name);

}