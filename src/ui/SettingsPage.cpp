#include "Pages.h"
#include "MainWindow.h"
#include "Theme.h"
#include "core/Settings.h"
#include "core/Java.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QSlider>
#include <QComboBox>
#include <QCheckBox>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QFileDialog>
#include <QScrollArea>
#include <QtConcurrent/QtConcurrent>
#include <QProcess>
#include <QFile>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

static int totalMemoryMB() {
#ifdef Q_OS_WIN
    MEMORYSTATUSEX st; st.dwLength = sizeof(st);
    if (GlobalMemoryStatusEx(&st)) return (int)(st.ullTotalPhys / (1024 * 1024));
    return 8192;
#elif defined(Q_OS_MACOS)
    QProcess p; p.start("sysctl", {"-n", "hw.memsize"});
    if (p.waitForFinished(3000)) return p.readAllStandardOutput().trimmed().toLongLong() / (1024 * 1024);
    return 8192;
#else
    QFile f("/proc/meminfo");
    if (f.open(QIODevice::ReadOnly)) {
        QString line = QString::fromUtf8(f.readLine());
        QStringList parts = line.split(' ', Qt::SkipEmptyParts);
        if (parts.size() >= 2) return parts[1].toLongLong() / 1024;
    }
    return 8192;
#endif
}

SettingsPage::SettingsPage(MainWindow *w) : QWidget(w), m_win(w) {
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(26, 22, 26, 22);
    outer->addWidget(UI::titleLabel(QStringLiteral("设置")));

    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *content = new QWidget;
    auto *lay = new QVBoxLayout(content);
    lay->setContentsMargins(0, 8, 8, 8);
    lay->setSpacing(16);

    // 内存
    auto *memCard = UI::card();
    memCard->addWidget(UI::titleLabel(QStringLiteral("内存分配")));
    int total = totalMemoryMB();
    m_maxMem = new QSlider(Qt::Horizontal);
    m_maxMem->setRange(512, qMax(4096, total));
    m_maxLabel = new QLabel;
    auto *maxRow = new QHBoxLayout;
    maxRow->addWidget(new QLabel(QStringLiteral("最大内存")), 0);
    maxRow->addWidget(m_maxMem, 1);
    maxRow->addWidget(m_maxLabel);
    memCard->addLayout(maxRow);
    m_minMem = new QSlider(Qt::Horizontal);
    m_minMem->setRange(256, 4096);
    m_minLabel = new QLabel;
    auto *minRow = new QHBoxLayout;
    minRow->addWidget(new QLabel(QStringLiteral("最小内存")), 0);
    minRow->addWidget(m_minMem, 1);
    minRow->addWidget(m_minLabel);
    memCard->addLayout(minRow);
    auto *autoBtn = UI::ghostButton(QStringLiteral("按本机内存自动推荐"));
    memCard->addWidget(autoBtn);
    lay->addWidget(memCard);

    // Java
    auto *javaCard = UI::card();
    javaCard->addWidget(UI::titleLabel(QStringLiteral("Java 运行时")));
    javaCard->addWidget(UI::subtitleLabel(QStringLiteral("选择「自动」时，启动器会按游戏版本需求自动检测，缺失则自动下载 Temurin JRE。")));
    m_javaBox = new QComboBox;
    javaCard->addWidget(m_javaBox);
    auto *javaBrowse = UI::ghostButton(QStringLiteral("手动指定 Java 路径…"));
    javaCard->addWidget(javaBrowse);
    lay->addWidget(javaCard);

    // 启动选项
    auto *optCard = UI::card();
    optCard->addWidget(UI::titleLabel(QStringLiteral("启动选项")));
    auto *form = new QFormLayout;
    m_jvmArgs = new QLineEdit;
    m_jvmArgs->setPlaceholderText(QStringLiteral("附加 JVM 参数，如 -XX:+UseG1GC"));
    form->addRow(QStringLiteral("JVM 参数："), m_jvmArgs);
    m_source = new QComboBox;
    m_source->addItems({QStringLiteral("官方源"), QStringLiteral("BMCLAPI 镜像（国内推荐）")});
    form->addRow(QStringLiteral("下载源："), m_source);
    m_gameDir = new QLineEdit;
    auto *gdRow = new QHBoxLayout;
    gdRow->addWidget(m_gameDir, 1);
    auto *gdBrowse = UI::ghostButton(QStringLiteral("浏览"));
    gdRow->addWidget(gdBrowse);
    form->addRow(QStringLiteral("游戏目录："), gdRow);
    m_clientId = new QLineEdit;
    m_clientId->setPlaceholderText(QStringLiteral("微软 Azure 应用 Client ID（微软登录需要）"));
    form->addRow(QStringLiteral("Client ID："), m_clientId);
    optCard->addLayout(form);
    m_isolation = new QCheckBox(QStringLiteral("版本隔离（每个版本独立目录）"));
    m_closeOnLaunch = new QCheckBox(QStringLiteral("启动游戏后隐藏启动器"));
    m_snapshots = new QCheckBox(QStringLiteral("下载页默认显示快照"));
    optCard->addWidget(m_isolation);
    optCard->addWidget(m_closeOnLaunch);
    optCard->addWidget(m_snapshots);
    lay->addWidget(optCard);
    lay->addStretch();

    scroll->setWidget(content);
    outer->addWidget(scroll, 1);

    // 事件
    connect(m_maxMem, &QSlider::valueChanged, this, [this](int v) {
        m_maxLabel->setText(QString::number(v) + " MB"); saveAll();
    });
    connect(m_minMem, &QSlider::valueChanged, this, [this](int v) {
        m_minLabel->setText(QString::number(v) + " MB"); saveAll();
    });
    connect(autoBtn, &QPushButton::clicked, this, &SettingsPage::autoMemory);
    connect(m_javaBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { saveAll(); });
    connect(javaBrowse, &QPushButton::clicked, this, &SettingsPage::browseJava);
    connect(m_jvmArgs, &QLineEdit::editingFinished, this, [this]() { saveAll(); });
    connect(m_source, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { saveAll(); });
    connect(m_gameDir, &QLineEdit::editingFinished, this, [this]() { saveAll(); });
    connect(gdBrowse, &QPushButton::clicked, this, &SettingsPage::browseGameDir);
    connect(m_clientId, &QLineEdit::editingFinished, this, [this]() { saveAll(); });
    connect(m_isolation, &QCheckBox::toggled, this, [this](bool) { saveAll(); });
    connect(m_closeOnLaunch, &QCheckBox::toggled, this, [this](bool) { saveAll(); });
    connect(m_snapshots, &QCheckBox::toggled, this, [this](bool) { saveAll(); });
}

void SettingsPage::refresh() {
    Settings &s = Settings::instance();
    m_maxMem->blockSignals(true);
    m_minMem->blockSignals(true);
    m_maxMem->setValue(s.maxMemory);
    m_minMem->setValue(s.minMemory);
    m_maxMem->blockSignals(false);
    m_minMem->blockSignals(false);
    m_maxLabel->setText(QString::number(s.maxMemory) + " MB");
    m_minLabel->setText(QString::number(s.minMemory) + " MB");
    m_jvmArgs->setText(s.jvmArgs);
    m_source->setCurrentIndex(s.downloadSource == "bmclapi" ? 1 : 0);
    m_gameDir->setText(s.gameDir());
    m_clientId->setText(s.msClientId);
    m_isolation->setChecked(s.versionIsolation);
    m_closeOnLaunch->setChecked(s.closeLauncherOnLaunch);
    m_snapshots->setChecked(s.showSnapshots);

    m_javaBox->blockSignals(true);
    m_javaBox->clear();
    m_javaBox->addItem(QStringLiteral("自动（推荐）"), QString());
    if (!s.javaPath.isEmpty()) m_javaBox->addItem(s.javaPath, s.javaPath);
    m_javaBox->setCurrentIndex(s.javaPath.isEmpty() ? 0 : 1);
    m_javaBox->blockSignals(false);
    // 异步扫描系统 Java
    QtConcurrent::run([this]() {
        auto javas = Java::detect();
        QMetaObject::invokeMethod(this, [this, javas]() {
            m_javaBox->blockSignals(true);
            for (const auto &j : javas) {
                QString label = QStringLiteral("Java %1  (%2)").arg(j.major).arg(j.path);
                if (m_javaBox->findData(j.path) < 0) m_javaBox->addItem(label, j.path);
            }
            m_javaBox->blockSignals(false);
        }, Qt::QueuedConnection);
    });
}

void SettingsPage::saveAll() {
    Settings &s = Settings::instance();
    s.maxMemory = m_maxMem->value();
    s.minMemory = m_minMem->value();
    s.jvmArgs = m_jvmArgs->text();
    s.downloadSource = m_source->currentIndex() == 1 ? "bmclapi" : "official";
    s.gameDirOverride = m_gameDir->text().trimmed();
    s.msClientId = m_clientId->text().trimmed();
    s.versionIsolation = m_isolation->isChecked();
    s.closeLauncherOnLaunch = m_closeOnLaunch->isChecked();
    s.showSnapshots = m_snapshots->isChecked();
    s.javaPath = m_javaBox->currentData().toString();
    s.save();
}

void SettingsPage::browseJava() {
    QString p = QFileDialog::getOpenFileName(this, QStringLiteral("选择 java 可执行文件"));
    if (p.isEmpty()) return;
    Settings::instance().javaPath = p;
    Settings::instance().save();
    refresh();
}

void SettingsPage::browseGameDir() {
    QString p = QFileDialog::getExistingDirectory(this, QStringLiteral("选择游戏目录"));
    if (p.isEmpty()) return;
    m_gameDir->setText(p);
    saveAll();
}

void SettingsPage::autoMemory() {
    int total = totalMemoryMB();
    int rec = qBound(2048, total / 2, 8192);
    m_maxMem->setValue(rec);
    m_minMem->setValue(512);
    saveAll();
}