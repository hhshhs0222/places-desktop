#pragma once
// 零依赖解压模块：raw DEFLATE (RFC1951) + ZIP 容器 + tar.gz。
// 仅供 places 启动器内部使用，避免引入第三方库，方便三平台打包。
#include <QByteArray>
#include <QString>
#include <QStringList>
#include <functional>

namespace Zip {

// 原始 deflate 解压（无 zlib/gzip 头）。成功返回 true。
bool inflateRaw(const QByteArray &in, QByteArray &out);
// zlib 包装（2 字节头 + deflate + adler32）
bool inflateZlib(const QByteArray &in, QByteArray &out);
// gzip 包装（RFC1952）
bool inflateGzip(const QByteArray &in, QByteArray &out);

struct Entry {
    QString name;
    QByteArray data;     // 解压后的内容
    bool isDir = false;
};

// 列出 zip 内所有条目名
QStringList listZip(const QString &zipPath);
// 读取单个条目内容（不存在返回空 QByteArray，ok 置 false）
QByteArray readEntry(const QString &zipPath, const QString &name, bool *ok = nullptr);
// 解压整个 zip 到 destDir。filter 为空则全部解压；否则仅解压 name 以 filter 开头的条目，
// 并去掉该前缀。返回是否成功。
bool extractZip(const QString &zipPath, const QString &destDir,
                const QString &stripPrefix = QString());
// 解压 tar.gz 到 destDir
bool extractTarGz(const QString &tarGzPath, const QString &destDir);

} // namespace Zip