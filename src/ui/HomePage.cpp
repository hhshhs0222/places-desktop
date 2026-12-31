#include "Pages.h"
#include "MainWindow.h"
#include "Theme.h"
#include "core/Settings.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QFrame>
#include <QMessageBox>
#include <QScrollBar>

HomePage::HomePage(MainWindow *w) : QWidget(w), m_win(w) {
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(26, 22, 26, 22);
    lay->setSpacing(16);

    // 横幅
    auto *banner = new QFrame;
    banner->setObjectName("banner");
    banner->setFixedHeight(118);
    auto *bl = new QVBoxLayout(banner);
    bl->setContentsMargins(28, 0, 28, 0);
    bl->setSpacing(4);
    bl->addStretch();
    auto *bt = new QLabel(QStringLiteral("places"));
    bt->setObjectName("bannerTitle");
    auto *bs = new QLabel(QStringLiteral("经典 · 流畅 · 跨平台 —— 你的 Minecraft Java 启动器"));
    bs->setObjectName("bannerSub");
    bl->addWidget(bt);
    bl->addWidget(bs);
    bl->addStretch();
    lay->addWidget(banner);

    // 账号 + 版本 两卡片
    auto *row = new QHBoxLayout;
    row->setSpacing(16);
    auto *accCard = UI::card();
    accCard->addWidget(UI::titleLabel(QStringLiteral("当前账号")));
    m_accountName = new QLabel(QStringLiteral("未登录"));
    m_accountName->setStyleSheet("font-size:18px;font-weight:700;");
    m_accountType = UI::subtitleLabel(QStringLiteral("请先添加账号"));
    accCard->addWidget(m_accountName);
    accCard->addWidget(m_accountType);
    auto *switchBtn = UI::ghostButton(QStringLiteral("管理账号"));
    connect(switchBtn, &QPushButton::clicked, this, [this]() { m_win->gotoPage(3); });
    accCard->addWidget(switchBtn);
    accCard->addStretch();
    row->addWidget(accCard, 1);

    auto *verCard = UI::card();
    verCard->addWidget(UI::titleLabel(QStringLiteral("游戏版本")));
    m_versionBox = new QComboBox;
    verCard->addWidget(m_versionBox);
    auto *refreshBtn = UI::ghostButton(QStringLiteral("刷新已安装"));
    connect(refreshBtn, &QPushButton::clicked, this, [this]() { refresh(); });
    verCard->addWidget(refreshBtn);
    verCard->addWidget(UI::subtitleLabel(QStringLiteral("在「下载」页可安装更多版本")));
    verCard->addStretch();
    row->addWidget(verCard, 1);
    lay->addLayout(row);

    // 启动按钮
    auto *launchRow = new QHBoxLayout;
    launchRow->addStretch();
    m_launchBtn = new QPushButton(QStringLiteral("启 动 游 戏"));
    m_launchBtn->setObjectName("launch");
    m_launchBtn->setCursor(Qt::PointingHandCursor);
    m_launchBtn->setMinimumWidth(280);
    connect(m_launchBtn, &QPushButton::clicked, this, &HomePage::doLaunch);
    launchRow->addWidget(m_launchBtn);
    launchRow->addStretch();
    lay->addLayout(launchRow);

    m_status = new QLabel(QStringLiteral("就绪"));
    m_status->setObjectName("muted");
    m_status->setAlignment(Qt::AlignCenter);
    lay->addWidget(m_status);

    m_progress = new QProgressBar;
    m_progress->setVisible(false);
    m_progress->setTextVisible(true);
    lay->addWidget(m_progress);

    // 日志
    auto *logCard = UI::card();
    logCard->addWidget(UI::titleLabel(QStringLiteral("运行日志")));
    m_log = new QPlainTextEdit;
    m_log->setReadOnly(true);
    m_log->setFixedHeight(150);
    m_log->setStyleSheet("font-family:Consolas,'Courier New',monospace;font-size:12px;");
    logCard->addWidget(m_log);
    lay->addWidget(logCard, 1);

    // 信号
    Minecraft *mc = m_win->mc();
    connect(mc, &Minecraft::gameLog, this, [this](const QString &l) {
        m_log->appendPlainText(l.trimmed());
        m_log->verticalScrollBar()->setValue(m_log->verticalScrollBar()->maximum());
    });
    connect(mc, &Minecraft::gameStarted, this, [this]() {
        m_status->setText(QStringLiteral("游戏已启动，祝游玩愉快！"));
        m_launchBtn->setEnabled(true);
        m_launchBtn->setText(QStringLiteral("启 动 游 戏"));
        if (Settings::instance().closeLauncherOnLaunch) m_win->hide();
    });
    connect(mc, &Minecraft::gameExited, this, [this](int code) {
        m_status->setText(QStringLiteral("游戏已退出（代码 %1）").arg(code));
        m_launchBtn->setEnabled(true);
        m_win->show();
    });
    connect(mc, &Minecraft::launchError, this, [this](const QString &e) {
        m_status->setText(QStringLiteral("启动失败：%1").arg(e));
        m_launchBtn->setEnabled(true);
        m_launchBtn->setText(QStringLiteral("启 动 游 戏"));
        m_progress->setVisible(false);
        QMessageBox::warning(this, QStringLiteral("启动失败"), e);
    });
    connect(mc, &Minecraft::installProgress, this, [this](int d, int t) {
        m_progress->setVisible(true);
        m_progress->setMaximum(t > 0 ? t : 0);
        m_progress->setValue(d);
        m_status->setText(QStringLiteral("正在下载游戏文件 %1 / %2").arg(d).arg(t));
    });
    connect(mc, &Minecraft::installFinished, this, [this](bool ok, const QString &err) {
        m_progress->setVisible(false);
        if (!ok) {
            m_status->setText(QStringLiteral("安装失败：%1").arg(err));
            m_launchBtn->setEnabled(true);
            m_launchBtn->setText(QStringLiteral("启 动 游 戏"));
            return;
        }
        refresh();
        if (!m_pendingLaunch.isEmpty()) {
            QString v = m_pendingLaunch; m_pendingLaunch.clear();
            m_win->mc()->launch(v, Settings::instance().accounts[Settings::instance().currentAccount]);
        }
    });
}

void HomePage::refresh() {
    Settings &s = Settings::instance();
    if (s.currentAccount >= 0 && s.currentAccount < s.accounts.size()) {
        const Account &a = s.accounts[s.currentAccount];
        m_accountName->setText(a.name);
        m_accountType->setText(a.typeName());
    } else {
        m_accountName->setText(QStringLiteral("未登录"));
        m_accountType->setText(QStringLiteral("请先添加账号"));
    }
    QString cur = m_versionBox->currentText();
    m_versionBox->clear();
    for (const auto &v : m_win->mc()->installedVersions())
        m_versionBox->addItem(v.id);
    if (!s.currentVersion.isEmpty() && m_versionBox->findText(s.currentVersion) >= 0)
        m_versionBox->setCurrentText(s.currentVersion);
    else if (!cur.isEmpty() && m_versionBox->findText(cur) >= 0)
        m_versionBox->setCurrentText(cur);
}

void HomePage::doLaunch() {
    Settings &s = Settings::instance();
    if (s.currentAccount < 0 || s.currentAccount >= s.accounts.size()) {
        QMessageBox::information(this, QStringLiteral("需要账号"),
                               QStringLiteral("请先在「账号」页添加一个账号。"));
        m_win->gotoPage(3);
        return;
    }
    QString ver = m_versionBox->currentText();
    if (ver.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("需要版本"),
                               QStringLiteral("还没有已安装的游戏版本，请先到「下载」页安装。"));
        m_win->gotoPage(1);
        return;
    }
    s.currentVersion = ver; s.save();
    m_launchBtn->setEnabled(false);
    m_launchBtn->setText(QStringLiteral("启 动 中 …"));
    m_status->setText(QStringLiteral("正在准备启动 %1 ...").arg(ver));
    m_log->clear();

    bool installed = false;
    for (const auto &v : m_win->mc()->installedVersions()) if (v.id == ver) installed = true;
    if (installed) {
        m_win->mc()->launch(ver, s.accounts[s.currentAccount]);
    } else {
        m_pendingLaunch = ver;
        m_win->mc()->installVersion(ver, MC::manifestUrlFor(ver));
    }
}