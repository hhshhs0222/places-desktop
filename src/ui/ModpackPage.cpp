#include "Pages.h"
#include "MainWindow.h"
#include "Theme.h"
#include "core/Modrinth.h"
#include "core/Settings.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QLabel>
#include <QProgressBar>
#include <QFileDialog>
#include <QMessageBox>
#include <QtConcurrent/QtConcurrent>

ModpackPage::ModpackPage(MainWindow *w) : QWidget(w), m_win(w) {
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(26, 22, 26, 22);
    lay->setSpacing(14);
    lay->addWidget(UI::titleLabel(QStringLiteral("整合包")));
    lay->addWidget(UI::subtitleLabel(QStringLiteral("从 Modrinth 搜索安装，或导入本地 .mrpack / .zip 整合包。")));

    auto *searchRow = new QHBoxLayout;
    m_search = new QLineEdit;
    m_search->setPlaceholderText(QStringLiteral("搜索整合包，如 Fabulously Optimized"));
    auto *searchBtn = UI::primaryButton(QStringLiteral("搜索"));
    auto *importBtn = UI::ghostButton(QStringLiteral("导入本地整合包"));
    searchRow->addWidget(m_search, 1);
    searchRow->addWidget(searchBtn);
    searchRow->addWidget(importBtn);
    lay->addLayout(searchRow);

    m_results = new QListWidget;
    lay->addWidget(m_results, 1);

    auto *actRow = new QHBoxLayout;
    auto *installBtn = UI::primaryButton(QStringLiteral("安装选中整合包"));
    m_status = new QLabel(QStringLiteral("输入关键词开始搜索"));
    m_status->setObjectName("muted");
    actRow->addWidget(installBtn);
    actRow->addWidget(m_status, 1);
    lay->addLayout(actRow);
    m_progress = new QProgressBar;
    m_progress->setVisible(false);
    lay->addWidget(m_progress);

    connect(searchBtn, &QPushButton::clicked, this, &ModpackPage::doSearch);
    connect(m_search, &QLineEdit::returnPressed, this, &ModpackPage::doSearch);
    connect(importBtn, &QPushButton::clicked, this, &ModpackPage::importLocal);
    connect(installBtn, &QPushButton::clicked, this, [this]() {
        auto *item = m_results->currentItem();
        if (!item) { QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("请先选择一个整合包")); return; }
        installHit(item->data(Qt::UserRole).toString());
    });
}

void ModpackPage::doSearch() {
    QString q = m_search->text().trimmed();
    m_status->setText(QStringLiteral("搜索中…"));
    m_results->clear();
    QtConcurrent::run([this, q]() {
        QString err;
        auto hits = Modrinth::search(q, &err);
        QMetaObject::invokeMethod(this, [this, hits, err]() {
            if (!err.isEmpty()) { m_status->setText(err); return; }
            m_status->setText(QStringLiteral("找到 %1 个结果").arg(hits.size()));
            for (const auto &h : hits) {
                QString text = h.title + "    ⬇ " + QString::number(h.downloads) + "\n" + h.description.left(90);
                auto *item = new QListWidgetItem(text);
                item->setData(Qt::UserRole, h.projectId);
                m_results->addItem(item);
            }
        }, Qt::QueuedConnection);
    });
}

void ModpackPage::installHit(const QString &projectId) {
    m_status->setText(QStringLiteral("正在安装整合包…"));
    m_progress->setVisible(true);
    m_progress->setMaximum(0);
    QtConcurrent::run([this, projectId]() {
        QString err;
        bool ok = Modrinth::installProject(projectId,
            [this](int d, int t) {
                QMetaObject::invokeMethod(this, [this, d, t]() {
                    m_progress->setMaximum(t > 0 ? t : 0); m_progress->setValue(d);
                }, Qt::QueuedConnection);
            },
            [this](QString l) {
                QMetaObject::invokeMethod(this, [this, l]() { m_status->setText(l); }, Qt::QueuedConnection);
            }, &err);
        QMetaObject::invokeMethod(this, [this, ok, err]() {
            m_progress->setVisible(false);
            m_status->setText(ok ? QStringLiteral("整合包安装完成，可在主页启动") : QStringLiteral("安装失败：%1").arg(err));
            if (ok) { m_win->home()->refresh(); m_win->refreshAccountChip(); }
            else QMessageBox::warning(this, QStringLiteral("安装失败"), err);
        }, Qt::QueuedConnection);
    });
}

void ModpackPage::importLocal() {
    QString path = QFileDialog::getOpenFileName(this, QStringLiteral("选择整合包"),
                                                QString(), QStringLiteral("整合包 (*.mrpack *.zip)"));
    if (path.isEmpty()) return;
    m_status->setText(QStringLiteral("正在导入…"));
    m_progress->setVisible(true);
    m_progress->setMaximum(0);
    QtConcurrent::run([this, path]() {
        QString err;
        bool ok = Modrinth::importLocalZip(path, QString(),
            [this](int d, int t) {
                QMetaObject::invokeMethod(this, [this, d, t]() {
                    m_progress->setMaximum(t > 0 ? t : 0); m_progress->setValue(d);
                }, Qt::QueuedConnection);
            },
            [this](QString l) {
                QMetaObject::invokeMethod(this, [this, l]() { m_status->setText(l); }, Qt::QueuedConnection);
            }, &err);
        QMetaObject::invokeMethod(this, [this, ok, err]() {
            m_progress->setVisible(false);
            m_status->setText(ok ? QStringLiteral("导入完成") : QStringLiteral("导入失败：%1").arg(err));
            if (ok) m_win->home()->refresh();
            else QMessageBox::warning(this, QStringLiteral("导入失败"), err);
        }, Qt::QueuedConnection);
    });
}