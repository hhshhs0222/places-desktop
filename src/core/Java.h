#pragma once
#include <QString>
#include <QList>
#include <functional>
#include "Models.h"

namespace Java {
    QList<JavaInfo> detect();                 // 扫描系统已安装 Java
    JavaInfo probe(const QString &javaExe);   // 运行 -version 解析
    JavaInfo bestFor(int requiredMajor);      // 选最合适的已安装 Java
    // 检测不到时自动从 Adoptium 下载对应 JRE，返回 java 可执行路径（同步，工作线程调用）。
    QString ensureJava(int requiredMajor, std::function<void(QString)> log, QString *err);
    QString javaExeName();                    // 平台相关 java / java.exe
}