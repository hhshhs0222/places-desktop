#include <QApplication>
#include <QIcon>
#include <QTimer>
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include "core/Settings.h"

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("places-launcher"));
    QApplication::setOrganizationName(QStringLiteral("MOUSTACHE"));
    QApplication::setApplicationDisplayName(QStringLiteral("places 启动器"));

    // 触发配置加载
    Settings::instance();

    app.setStyleSheet(UI::styleSheet());
    app.setWindowIcon(QIcon(QStringLiteral(":/icon.png")));

    MainWindow w;
    w.show();

    // 无头截图模式：places-launcher --screenshot <path>
    QStringList args = app.arguments();
    int idx = args.indexOf("--screenshot");
    if (idx >= 0 && idx + 1 < args.size()) {
        QString path = args[idx + 1];
        QTimer::singleShot(1500, [&w, path]() {
            w.grab().save(path);
            QApplication::quit();
        });
    }
    return app.exec();
}