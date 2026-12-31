#include "Pages.h"
#include "MainWindow.h"
#include "Theme.h"
#include "core/Settings.h"
#include "core/Auth.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QMessageBox>
#include <QDesktopServices>
#include <QUrl>
#include <QtConcurrent/QtConcurrent>

SkinPage::SkinPage(MainWindow *w) : QWidget(w), m_win(w) {
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(26, 22, 26, 22);
    lay->setSpacing(16);
    lay->addWidget(UI::titleLabel(QStringLiteral("第三方皮肤站")));
    lay->addWidget(UI::subtitleLabel(QStringLiteral(
        "通过 authlib-injector 实现外置登录，可在 LittleSkin 等皮肤站使用自定义皮肤与披风。"
        "登录成功后会自动添加到账号列表。")));

    auto *stationCard = UI::card();
    stationCard->addWidget(UI::titleLabel(QStringLiteral("皮肤站地址")));
    m_url = new QLineEdit(Settings::instance().skinUrl);
    stationCard->addWidget(m_url);
    auto *presetRow = new QHBoxLayout;
    auto *littleSkin = UI::ghostButton(QStringLiteral("LittleSkin"));
    auto *openWeb = UI::ghostButton(QStringLiteral("打开皮肤站网站"));
    presetRow->addWidget(littleSkin);
    presetRow->addWidget(openWeb);
    presetRow->addStretch();
    stationCard->addLayout(presetRow);
    lay->addWidget(stationCard);

    auto *loginCard = UI::card();
    loginCard->addWidget(UI::titleLabel(QStringLiteral("登录皮肤站")));
    auto *form = new QFormLayout;
    m_user = new QLineEdit;
    m_pass = new QLineEdit;
    m_pass->setEchoMode(QLineEdit::Password);
    form->addRow(QStringLiteral("邮箱/用户名："), m_user);
    form->addRow(QStringLiteral("密码："), m_pass);
    loginCard->addLayout(form);
    auto *loginBtn = UI::primaryButton(QStringLiteral("登录并添加账号"));
    loginCard->addWidget(loginBtn);
    m_status = new QLabel;
    m_status->setObjectName("muted");
    m_status->setWordWrap(true);
    loginCard->addWidget(m_status);
    lay->addWidget(loginCard);
    lay->addStretch();

    connect(littleSkin, &QPushButton::clicked, this, [this]() {
        m_url->setText(QStringLiteral("https://littleskin.cn/api/yggdrasil"));
        Settings::instance().skinUrl = m_url->text();
        Settings::instance().save();
    });
    connect(openWeb, &QPushButton::clicked, this, [this]() {
        QString u = m_url->text().trimmed();
        // 由 API 根推导站点主页
        u.replace("/api/yggdrasil", "");
        QDesktopServices::openUrl(QUrl(u));
    });
    connect(m_url, &QLineEdit::editingFinished, this, [this]() {
        Settings::instance().skinUrl = m_url->text().trimmed();
        Settings::instance().save();
    });
    connect(loginBtn, &QPushButton::clicked, this, &SkinPage::login);
}

void SkinPage::login() {
    QString url = m_url->text().trimmed();
    QString user = m_user->text().trimmed();
    QString pass = m_pass->text();
    if (url.isEmpty() || user.isEmpty() || pass.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("请填写完整信息"));
        return;
    }
    Settings::instance().skinUrl = url;
    Settings::instance().save();
    m_status->setText(QStringLiteral("登录中…"));
    QtConcurrent::run([this, url, user, pass]() {
        QString err;
        Account a = Auth::loginYggdrasil(url, user, pass, &err);
        QMetaObject::invokeMethod(this, [this, a, err]() {
            if (!a.uuid.isEmpty()) {
                Settings &s = Settings::instance();
                s.accounts.append(a);
                s.currentAccount = s.accounts.size() - 1;
                s.save();
                m_win->refreshAccountChip();
                m_win->home()->refresh();
                m_status->setText(QStringLiteral("登录成功：%1（已设为当前账号）").arg(a.name));
            } else {
                m_status->setText(QStringLiteral("登录失败：%1").arg(err));
            }
        }, Qt::QueuedConnection);
    });
}