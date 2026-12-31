#pragma once
#include <QWidget>
#include "core/Minecraft.h"

class MainWindow;
class QLineEdit;
class QComboBox;
class QListWidget;
class QSlider;
class QLabel;
class QProgressBar;
class QPlainTextEdit;
class QCheckBox;
class QPushButton;

// 主页：横幅 + 账号/版本卡片 + 启动按钮 + 日志
class HomePage : public QWidget {
    Q_OBJECT
public:
    explicit HomePage(MainWindow *w);
    void refresh();
private:
    void doLaunch();
    MainWindow *m_win;
    QLabel *m_accountName; QLabel *m_accountType;
    QComboBox *m_versionBox;
    QPushButton *m_launchBtn;
    QLabel *m_status;
    QPlainTextEdit *m_log;
    QProgressBar *m_progress;
    QString m_pendingLaunch;
};

// 下载：游戏版本 + 自定义网址
class DownloadPage : public QWidget {
    Q_OBJECT
public:
    explicit DownloadPage(MainWindow *w);
private:
    void loadManifest();
    void installSelected();
    void downloadUrl();
    MainWindow *m_win;
    QLineEdit *m_search;
    QComboBox *m_typeFilter;
    QListWidget *m_list;
    QPushButton *m_installBtn;
    QLabel *m_dlStatus;
    QProgressBar *m_dlProgress;
    QLineEdit *m_urlEdit; QLineEdit *m_pathEdit;
    QList<VersionEntry> m_versions;
};

// 整合包：Modrinth 搜索 + 本地导入
class ModpackPage : public QWidget {
    Q_OBJECT
public:
    explicit ModpackPage(MainWindow *w);
private:
    void doSearch();
    void installHit(const QString &projectId);
    void importLocal();
    MainWindow *m_win;
    QLineEdit *m_search;
    QListWidget *m_results;
    QLabel *m_status;
    QProgressBar *m_progress;
};

// 账号管理
class AccountPage : public QWidget {
    Q_OBJECT
public:
    explicit AccountPage(MainWindow *w);
    void refresh();
private:
    void addOffline();
    void addMicrosoft();
    void addYggdrasil();
    void removeSelected();
    MainWindow *m_win;
    QListWidget *m_list;
};

// 皮肤站
class SkinPage : public QWidget {
    Q_OBJECT
public:
    explicit SkinPage(MainWindow *w);
private:
    void login();
    MainWindow *m_win;
    QLineEdit *m_url; QLineEdit *m_user; QLineEdit *m_pass;
    QLabel *m_status;
};

// 设置
class SettingsPage : public QWidget {
    Q_OBJECT
public:
    explicit SettingsPage(MainWindow *w);
    void refresh();
private:
    void saveAll();
    void browseJava();
    void browseGameDir();
    void autoMemory();
    MainWindow *m_win;
    QSlider *m_maxMem; QSlider *m_minMem;
    QLabel *m_maxLabel; QLabel *m_minLabel;
    QComboBox *m_javaBox;
    QLineEdit *m_jvmArgs;
    QComboBox *m_source;
    QCheckBox *m_isolation; QCheckBox *m_closeOnLaunch; QCheckBox *m_snapshots;
    QLineEdit *m_gameDir; QLineEdit *m_clientId;
};