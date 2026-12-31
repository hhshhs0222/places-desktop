#include "MainWindow.h"
#include "Theme.h"
#include "Pages.h"
#include "core/Settings.h"
#include <QStackedWidget>
#include <QButtonGroup>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QFrame>
#include <QMouseEvent>
#include <QEvent>
#include <QSizeGrip>
#include <QApplication>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("places 启动器"));
    setWindowFlags(Qt::FramelessWindowHint);
    resize(1040, 700);
    setMinimumSize(900, 600);

    m_mc = new Minecraft(this);

    auto *root = new QWidget;
    root->setObjectName("root");
    auto *rootLay = new QVBoxLayout(root);
    rootLay->setContentsMargins(0, 0, 0, 0);
    rootLay->setSpacing(0);
    rootLay->addWidget(buildTitleBar());

    auto *body = new QWidget;
    auto *bodyLay = new QHBoxLayout(body);
    bodyLay->setContentsMargins(0, 0, 0, 0);
    bodyLay->setSpacing(0);
    bodyLay->addWidget(buildSidebar());

    m_stack = new QStackedWidget;
    m_home = new HomePage(this);
    m_stack->addWidget(m_home);                       // 0
    m_stack->addWidget(new DownloadPage(this));       // 1
    m_stack->addWidget(new ModpackPage(this));        // 2
    m_stack->addWidget(new AccountPage(this));        // 3
    m_stack->addWidget(new SkinPage(this));           // 4
    m_stack->addWidget(new SettingsPage(this));       // 5
    bodyLay->addWidget(m_stack, 1);
    rootLay->addWidget(body, 1);

    auto *gripRow = new QHBoxLayout;
    gripRow->setContentsMargins(0, 0, 4, 4);
    gripRow->addStretch();
    gripRow->addWidget(new QSizeGrip(root));
    rootLay->addLayout(gripRow);

    setCentralWidget(root);
    gotoPage(0);
    refreshAccountChip();
}

QWidget *MainWindow::buildTitleBar() {
    auto *bar = new QWidget;
    bar->setObjectName("titleBar");
    bar->setFixedHeight(m_titleHeight);
    auto *lay = new QHBoxLayout(bar);
    lay->setContentsMargins(16, 0, 8, 0);
    auto *brand = new QLabel(QStringLiteral("places"));
    brand->setObjectName("brand");
    auto *sub = new QLabel(QStringLiteral("Minecraft Java 启动器"));
    sub->setObjectName("brandSub");
    lay->addWidget(brand);
    lay->addWidget(sub);
    lay->addStretch();

    auto *minBtn = new QPushButton(QStringLiteral("—"));
    minBtn->setObjectName("winBtn");
    minBtn->setFixedSize(38, 30);
    auto *maxBtn = new QPushButton(QStringLiteral("□"));
    maxBtn->setObjectName("winBtn");
    maxBtn->setFixedSize(38, 30);
    auto *closeBtn = new QPushButton(QStringLiteral("✕"));
    closeBtn->setObjectName("winBtn");
    closeBtn->setFixedSize(38, 30);
    closeBtn->setObjectName("winClose");
    minBtn->setCursor(Qt::PointingHandCursor);
    maxBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setCursor(Qt::PointingHandCursor);
    connect(minBtn, &QPushButton::clicked, this, &MainWindow::showMinimized);
    connect(maxBtn, &QPushButton::clicked, this, [this]() {
        if (isMaximized()) showNormal(); else showMaximized();
    });
    connect(closeBtn, &QPushButton::clicked, this, &MainWindow::close);
    lay->addWidget(minBtn);
    lay->addWidget(maxBtn);
    lay->addWidget(closeBtn);
    return bar;
}

QWidget *MainWindow::buildSidebar() {
    auto *side = new QWidget;
    side->setObjectName("sidebar");
    side->setFixedWidth(190);
    auto *lay = new QVBoxLayout(side);
    lay->setContentsMargins(12, 16, 12, 16);
    lay->setSpacing(4);

    auto *section = new QLabel(QStringLiteral("导航"));
    section->setObjectName("navSection");
    lay->addWidget(section);

    m_navGroup = new QButtonGroup(this);
    m_navGroup->setExclusive(true);
    const QStringList names = {QStringLiteral("🏠  主页"), QStringLiteral("⬇  下载"),
                               QStringLiteral("📦  整合包"), QStringLiteral("👤  账号"),
                               QStringLiteral("🎨  皮肤站"), QStringLiteral("⚙  设置")};
    for (int i = 0; i < names.size(); i++) {
        auto *b = new QPushButton(names[i]);
        b->setObjectName("navBtn");
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        m_navGroup->addButton(b, i);
        lay->addWidget(b);
        connect(b, &QPushButton::clicked, this, [this, i]() { gotoPage(i); });
    }
    lay->addStretch();

    auto *chip = new QWidget;
    m_chip = chip;
    chip->setObjectName("accountChip");
    chip->setCursor(Qt::PointingHandCursor);
    auto *chipLay = new QVBoxLayout(chip);
    chipLay->setContentsMargins(14, 12, 14, 12);
    chipLay->setSpacing(2);
    m_chipName = new QLabel(QStringLiteral("未登录"));
    m_chipName->setObjectName("chipName");
    m_chipType = new QLabel(QStringLiteral("点击添加账号"));
    m_chipType->setObjectName("chipType");
    chipLay->addWidget(m_chipName);
    chipLay->addWidget(m_chipType);
    lay->addWidget(chip);
    // 点击芯片跳转账号页
    chip->installEventFilter(this);
    return side;
}

bool MainWindow::eventFilter(QObject *obj, QEvent *e) {
    if (obj == m_chip && e->type() == QEvent::MouseButtonPress) {
        gotoPage(3);
        return true;
    }
    return QMainWindow::eventFilter(obj, e);
}

void MainWindow::gotoPage(int index) {
    m_stack->setCurrentIndex(index);
    if (auto *b = m_navGroup->button(index)) b->setChecked(true);
    if (index == 0) m_home->refresh();
    if (index == 3) static_cast<AccountPage *>(m_stack->widget(3))->refresh();
    refreshAccountChip();
}

void MainWindow::refreshAccountChip() {
    Settings &s = Settings::instance();
    if (s.currentAccount >= 0 && s.currentAccount < s.accounts.size()) {
        const Account &a = s.accounts[s.currentAccount];
        m_chipName->setText(a.name);
        m_chipType->setText(a.typeName());
    } else {
        m_chipName->setText(QStringLiteral("未登录"));
        m_chipType->setText(QStringLiteral("点击添加账号"));
    }
}

void MainWindow::mousePressEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton && e->position().y() < m_titleHeight) {
        m_dragging = true;
        m_dragPos = e->globalPosition().toPoint() - frameGeometry().topLeft();
    }
    QMainWindow::mousePressEvent(e);
}

void MainWindow::mouseMoveEvent(QMouseEvent *e) {
    if (m_dragging && (e->buttons() & Qt::LeftButton)) {
        move(e->globalPosition().toPoint() - m_dragPos);
    }
    QMainWindow::mouseMoveEvent(e);
}

void MainWindow::mouseReleaseEvent(QMouseEvent *e) {
    m_dragging = false;
    QMainWindow::mouseReleaseEvent(e);
}