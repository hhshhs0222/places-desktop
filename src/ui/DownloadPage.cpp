#include "Pages.h"
#include "MainWindow.h"
#include "Theme.h"
#include "core/Settings.h"
#include "core/Net.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTabWidget>
#include <QLineEdit>
#include <QComboBox>
#include <QListWidget>
#include <QPushButton>
#include <QLabel>
#include <QProgressBar>
#include <QFileDialog>
#include <QMessageBox>

DownloadPage::DownloadPage(MainWindow *w) : QWidget(w), m_win(w) {
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(26, 22, 26, 22);
    lay->addWidget(UI::titleLabel(QStringLiteral("下载中心")));

    auto *tabs = new QTabWidget;
    lay->addWidget(tabs, 1);

    // ---- 游戏版本 ----
    auto *gameTab = new QWidget;
    auto *gl = new QVBoxLayout(gameTab);
    gl->setContentsMargins(16, 16, 16, 16);
    gl->setSpacing(12);
    auto *filterRow = new QHBoxLayout;
    m_search = new QLineEdit;
    m_search->setPlaceholderText(QStringLiteral("搜索版本号，如 1.20.1"));
    m_typeFilter = new QComboBox;
    m_typeFilter->addItems({QStringLiteral("全部"), QStringLiteral("正式版"), QStringLiteral("快照")});
    auto *refreshBtn = UI::primaryButton(QStringLiteral("刷新清单"));
    filterRow->addWidget(m_search, 1);
    filterRow->addWidget(m_typeFilter);
    filterRow->addWidget(refreshBtn);
    gl->addLayout(filterRow);

    m_list = new QListWidget;
    gl->addWidget(m_list, 1);

    auto *actRow = new QHBoxLayout;
    m_installBtn = UI::primaryButton(QStringLiteral("安装选中版本"));
    m_dlStatus = new QLabel(QStringLiteral("点击「刷新清单」获取可下载版本"));
    m_dlStatus->setObjectName("muted");
    actRow->addWidget(m_installBtn);
    actRow->addWidget(m_dlStatus, 1);
    gl->addLayout(actRow);
    m_dlProgress = new QProgressBar;
    m_dlProgress->setVisible(false);
    gl->addWidget(m_dlProgress);
    tabs->addTab(gameTab, QStringLiteral("游戏版本"));

    connect(refreshBtn, &QPushButton::clicked, this, &DownloadPage::loadManifest);
    connect(m_installBtn, &QPushButton::clicked, this, &DownloadPage::installSelected);
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &) {
        // 重新过滤
        m_list->clear();
        QString kw = m_search->text().trimmed();
        int tf = m_typeFilter->currentIndex();
        for (const auto &v : m_versions) {
            if (!kw.isEmpty() && !v.id.contains(kw, Qt::CaseInsensitive)) continue;
            if (tf == 1 && v.type != "release") continue;
            if (tf == 2 && v.type == "release") continue;
            QString label = v.id + "    [" + v.type + "]" + (v.installed ? "  ✓已安装" : "");
            auto *item = new QListWidgetItem(label);
            item->setData(Qt::UserRole, v.id);
            m_list->addItem(item);
        }
    });
    connect(m_typeFilter, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        emit m_search->textChanged(m_search->text());
    });

    // ---- 自定义网址 ----
    auto *urlTab = new QWidget;
    auto *ul = new QVBoxLayout(urlTab);
    ul->setContentsMargins(16, 16, 16, 16);
    ul->setSpacing(12);
    ul->addWidget(UI::subtitleLabel(QStringLiteral("粘贴任意直链下载文件（模组、资源包等），保存到指定位置。")));
    m_urlEdit = new QLineEdit;
    m_urlEdit->setPlaceholderText(QStringLiteral("https://example.com/file.jar"));
    ul->addWidget(m_urlEdit);
    auto *pathRow = new QHBoxLayout;
    m_pathEdit = new QLineEdit;
    m_pathEdit->setPlaceholderText(QStringLiteral("保存到的完整路径"));
    auto *browseBtn = UI::ghostButton(QStringLiteral("浏览…"));
    pathRow->addWidget(m_pathEdit, 1);
    pathRow->addWidget(browseBtn);
    ul->addLayout(pathRow);
    auto *dlBtn = UI::primaryButton(QStringLiteral("开始下载"));
    ul->addWidget(dlBtn);
    auto *urlProgress = new QProgressBar;
    urlProgress->setVisible(false);
    ul->addWidget(urlProgress);
    auto *urlStatus = new QLabel;
    urlStatus->setObjectName("muted");
    ul->addWidget(urlStatus);
    ul->addStretch();
    tabs->addTab(urlTab, QStringLiteral("自定义网址"));

    connect(browseBtn, &QPushButton::clicked, this, [this]() {
        QString p = QFileDialog::getSaveFileName(this, QStringLiteral("保存到"));
        if (!p.isEmpty()) m_pathEdit->setText(p);
    });
    connect(dlBtn, &QPushButton::clicked, this, [this, urlProgress, urlStatus]() {
        QString url = m_urlEdit->text().trimmed();
        QString path = m_pathEdit->text().trimmed();
        if (url.isEmpty() || path.isEmpty()) {
            QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("请填写网址和保存路径"));
            return;
        }
        auto *dl = new Downloader(this);
        dl->add({url, path, QString(), 0});
        urlProgress->setVisible(true);
        urlProgress->setMaximum(0);
        urlStatus->setText(QStringLiteral("下载中…"));
        connect(dl, &Downloader::finished, this, [dl, urlProgress, urlStatus](bool ok, const QString &err) {
            urlProgress->setVisible(false);
            urlStatus->setText(ok ? QStringLiteral("下载完成") : QStringLiteral("失败：%1").arg(err));
            dl->deleteLater();
        });
        dl->start();
    });

    // 安装进度（与主页共享 mc 信号）
    Minecraft *mc = m_win->mc();
    connect(mc, &Minecraft::manifestReady, this, [this](const QList<VersionEntry> &vs) {
        m_versions = vs;
        m_dlStatus->setText(QStringLiteral("共 %1 个版本").arg(vs.size()));
        emit m_search->textChanged(m_search->text());
    });
    connect(mc, &Minecraft::manifestError, this, [this](const QString &e) {
        m_dlStatus->setText(e);
    });
    connect(mc, &Minecraft::installProgress, this, [this](int d, int t) {
        m_dlProgress->setVisible(true);
        m_dlProgress->setMaximum(t > 0 ? t : 0);
        m_dlProgress->setValue(d);
    });
    connect(mc, &Minecraft::installFinished, this, [this](bool ok, const QString &err) {
        m_dlProgress->setVisible(false);
        m_installBtn->setEnabled(true);
        m_dlStatus->setText(ok ? QStringLiteral("安装完成") : QStringLiteral("安装失败：%1").arg(err));
        if (ok) loadManifest();
    });
}

void DownloadPage::loadManifest() {
    m_dlStatus->setText(QStringLiteral("正在获取版本清单…"));
    m_win->mc()->fetchManifest();
}

void DownloadPage::installSelected() {
    auto *item = m_list->currentItem();
    if (!item) {
        QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("请先选择一个版本"));
        return;
    }
    QString id = item->data(Qt::UserRole).toString();
    QString url;
    for (const auto &v : m_versions) if (v.id == id) url = v.url;
    m_installBtn->setEnabled(false);
    m_dlStatus->setText(QStringLiteral("正在安装 %1 …").arg(id));
    m_win->mc()->installVersion(id, url);
}

void DownloadPage::downloadUrl() {}