#include "Pages.h"
#include "MainWindow.h"
#include "Theme.h"
#include "core/Settings.h"
#include "core/Auth.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QListWidget>
#include <QPushButton>
#include <QLabel>
#include <QInputDialog>
#include <QProgressDialog>
#include <QMessageBox>
#include <QDialog>
#include <QLineEdit>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QtConcurrent/QtConcurrent>

AccountPage::AccountPage(MainWindow *w) : QWidget(w), m_win(w) {
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(26, 22, 26, 22);
    lay->setSpacing(14);
    lay->addWidget(UI::titleLabel(QStringLiteral("账号管理")));
    lay->addWidget(UI::subtitleLabel(QStringLiteral("双击账号设为当前。支持微软正版、离线账号与第三方皮肤站外置登录。")));

    m_list = new QListWidget;
    lay->addWidget(m_list, 1);
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        int idx = item->data(Qt::UserRole).toInt();
        Settings::instance().currentAccount = idx;
        Settings::instance().save();
        refresh();
        m_win->refreshAccountChip();
        m_win->home()->refresh();
    });

    auto *btnRow = new QHBoxLayout;
    auto *offBtn = UI::primaryButton(QStringLiteral("添加离线账号"));
    auto *msBtn = UI::ghostButton(QStringLiteral("微软登录"));
    auto *ygBtn = UI::ghostButton(QStringLiteral("外置登录"));
    auto *delBtn = UI::ghostButton(QStringLiteral("删除选中"));
    delBtn->setProperty("danger", true);
    btnRow->addWidget(offBtn);
    btnRow->addWidget(msBtn);
    btnRow->addWidget(ygBtn);
    btnRow->addStretch();
    btnRow->addWidget(delBtn);
    lay->addLayout(btnRow);

    connect(offBtn, &QPushButton::clicked, this, &AccountPage::addOffline);
    connect(msBtn, &QPushButton::clicked, this, &AccountPage::addMicrosoft);
    connect(ygBtn, &QPushButton::clicked, this, &AccountPage::addYggdrasil);
    connect(delBtn, &QPushButton::clicked, this, &AccountPage::removeSelected);
}

void AccountPage::refresh() {
    m_list->clear();
    Settings &s = Settings::instance();
    for (int i = 0; i < s.accounts.size(); i++) {
        const Account &a = s.accounts[i];
        QString text = a.name + "    [" + a.typeName() + "]" + (i == s.currentAccount ? "  ★当前" : "");
        auto *item = new QListWidgetItem(text);
        item->setData(Qt::UserRole, i);
        m_list->addItem(item);
    }
}

void AccountPage::addOffline() {
    bool ok = false;
    QString name = QInputDialog::getText(this, QStringLiteral("离线账号"),
                                         QStringLiteral("玩家名（3-16 位字母数字下划线）："),
                                         QLineEdit::Normal, QString(), &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    Account a = Auth::makeOffline(name.trimmed());
    Settings &s = Settings::instance();
    s.accounts.append(a);
    s.currentAccount = s.accounts.size() - 1;
    s.save();
    refresh();
    m_win->refreshAccountChip();
    m_win->home()->refresh();
}

void AccountPage::addMicrosoft() {
    QString clientId = Settings::instance().msClientId.trimmed();
    if (clientId.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("需要 Client ID"),
            QStringLiteral("微软登录需要 Azure 应用 Client ID。请到「设置」页填写（README 附有免费注册教程）。"));
        m_win->gotoPage(5);
        return;
    }
    auto *dlg = new QProgressDialog(QStringLiteral("正在发起微软登录…"), QStringLiteral("取消"), 0, 0, this);
    dlg->setWindowTitle(QStringLiteral("微软登录"));
    dlg->setWindowModality(Qt::WindowModal);
    dlg->setMinimumDuration(0);
    dlg->show();
    QtConcurrent::run([this, clientId, dlg]() {
        QString err;
        Account a = Auth::loginMicrosoft(clientId, [dlg](QString l) {
            QMetaObject::invokeMethod(dlg, [dlg, l]() { dlg->setLabelText(l); }, Qt::QueuedConnection);
        }, &err);
        QMetaObject::invokeMethod(this, [this, a, err, dlg]() {
            dlg->close(); dlg->deleteLater();
            if (!a.uuid.isEmpty()) {
                Settings &s = Settings::instance();
                s.accounts.append(a);
                s.currentAccount = s.accounts.size() - 1;
                s.save(); refresh(); m_win->refreshAccountChip(); m_win->home()->refresh();
                QMessageBox::information(this, QStringLiteral("登录成功"), QStringLiteral("欢迎，%1").arg(a.name));
            } else {
                QMessageBox::warning(this, QStringLiteral("登录失败"), err);
            }
        }, Qt::QueuedConnection);
    });
}

void AccountPage::addYggdrasil() {
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("外置登录（皮肤站）"));
    auto *form = new QFormLayout(&dlg);
    auto *url = new QLineEdit(Settings::instance().skinUrl);
    auto *user = new QLineEdit;
    auto *pass = new QLineEdit;
    pass->setEchoMode(QLineEdit::Password);
    form->addRow(QStringLiteral("皮肤站 API："), url);
    form->addRow(QStringLiteral("邮箱/用户名："), user);
    form->addRow(QStringLiteral("密码："), pass);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;
    QString u = url->text().trimmed(), us = user->text().trimmed(), pw = pass->text();
    QtConcurrent::run([this, u, us, pw]() {
        QString err;
        Account a = Auth::loginYggdrasil(u, us, pw, &err);
        QMetaObject::invokeMethod(this, [this, a, err]() {
            if (!a.uuid.isEmpty()) {
                Settings &s = Settings::instance();
                s.accounts.append(a);
                s.currentAccount = s.accounts.size() - 1;
                s.save(); refresh(); m_win->refreshAccountChip(); m_win->home()->refresh();
                QMessageBox::information(this, QStringLiteral("登录成功"), QStringLiteral("欢迎，%1").arg(a.name));
            } else QMessageBox::warning(this, QStringLiteral("登录失败"), err);
        }, Qt::QueuedConnection);
    });
}

void AccountPage::removeSelected() {
    auto *item = m_list->currentItem();
    if (!item) return;
    int idx = item->data(Qt::UserRole).toInt();
    Settings &s = Settings::instance();
    if (idx < 0 || idx >= s.accounts.size()) return;
    s.accounts.removeAt(idx);
    if (s.currentAccount >= s.accounts.size()) s.currentAccount = s.accounts.size() - 1;
    s.save();
    refresh();
    m_win->refreshAccountChip();
    m_win->home()->refresh();
}