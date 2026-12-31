#include "Theme.h"
#include <QGraphicsDropShadowEffect>
#include <QColor>

Card::Card(QWidget *parent) : QFrame(parent) {
    setObjectName("card");
    m_lay = new QVBoxLayout(this);
    m_lay->setContentsMargins(20, 18, 20, 18);
    m_lay->setSpacing(12);
    auto *shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(18);
    shadow->setColor(QColor(31, 41, 55, 18));
    shadow->setOffset(0, 3);
    setGraphicsEffect(shadow);
}

namespace UI {

QString styleSheet() {
    return QStringLiteral(R"(
* { font-family: "Microsoft YaHei", "PingFang SC", "Noto Sans CJK SC", "Segoe UI", sans-serif; }
QMainWindow, QWidget#root { background: #f4f6fb; }
QWidget { color: #232a35; font-size: 14px; }

/* 标题栏 */
QWidget#titleBar { background: #ffffff; border-bottom: 1px solid #e6eaf2; }
QLabel#brand { font-size: 17px; font-weight: 700; color: #2f6fed; }
QLabel#brandSub { font-size: 12px; color: #9aa4b2; }
QPushButton#winBtn { background: transparent; border: none; border-radius: 6px;
    color: #6b7684; font-size: 15px; padding: 4px 10px; }
QPushButton#winBtn:hover { background: #eef1f7; color: #232a35; }
QPushButton#winClose:hover { background: #e81123; color: #ffffff; }

/* 侧边栏 */
QWidget#sidebar { background: #ffffff; border-right: 1px solid #e6eaf2; }
QPushButton#navBtn { background: transparent; border: none; border-radius: 10px;
    text-align: left; padding: 11px 16px; font-size: 14px; color: #4a5568; }
QPushButton#navBtn:hover { background: #f0f4fc; color: #2f6fed; }
QPushButton#navBtn:checked { background: #e7effe; color: #2f6fed; font-weight: 600; }
QLabel#navSection { color: #aab2c0; font-size: 11px; padding: 6px 16px; letter-spacing: 1px; }
QWidget#accountChip { background: #f5f8ff; border: 1px solid #e2eafc; border-radius: 12px; }
QLabel#chipName { font-weight: 600; color: #232a35; }
QLabel#chipType { color: #8a94a6; font-size: 12px; }

/* 卡片 */
QFrame#card { background: #ffffff; border: 1px solid #e9edf5; border-radius: 14px; }
QLabel#cardTitle { font-size: 16px; font-weight: 700; color: #1f2733; }
QLabel#cardSub { font-size: 12px; color: #8a94a6; }
QLabel#h1 { font-size: 24px; font-weight: 800; color: #1f2733; }
QLabel#muted { color: #8a94a6; }

/* 横幅 */
QFrame#banner { border-radius: 16px; border: none;
    background: qlineargradient(x1:0,y1:0,x2:1,y2:1, stop:0 #2f6fed, stop:0.55 #4f86f7, stop:1 #7aa8ff); }
QLabel#bannerTitle { color: #ffffff; font-size: 30px; font-weight: 800; }
QLabel#bannerSub { color: rgba(255,255,255,0.85); font-size: 13px; }

/* 按钮 */
QPushButton { background: #ffffff; border: 1px solid #d7deea; border-radius: 9px;
    padding: 8px 16px; color: #33404f; font-size: 13px; }
QPushButton:hover { border-color: #2f6fed; color: #2f6fed; background: #f6f9ff; }
QPushButton:pressed { background: #eaf1fe; }
QPushButton:disabled { color: #b6bec9; border-color: #e6eaf2; background: #f6f7f9; }
QPushButton#primary { background: #2f6fed; border: none; color: #ffffff; font-weight: 600;
    padding: 10px 20px; border-radius: 10px; }
QPushButton#primary:hover { background: #2559d0; }
QPushButton#primary:pressed { background: #1e4bb0; }
QPushButton#primary:disabled { background: #b9c8e8; }
QPushButton#launch { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #2f6fed, stop:1 #5b8def);
    border: none; color: #ffffff; font-size: 18px; font-weight: 800; border-radius: 14px; padding: 16px 40px; }
QPushButton#launch:hover { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #2559d0, stop:1 #4f7fe0); }
QPushButton#launch:pressed { background: #1e4bb0; }
QPushButton#launch:disabled { background: #c2cfe9; }
QPushButton#ghost { background: transparent; border: 1px solid #d7deea; }
QPushButton#danger:hover { border-color: #e81123; color: #e81123; background: #fff5f5; }

/* 输入 */
QLineEdit, QComboBox, QSpinBox, QPlainTextEdit, QTextEdit {
    background: #ffffff; border: 1px solid #d7deea; border-radius: 9px; padding: 8px 12px;
    selection-background-color: #2f6fed; }
QLineEdit:focus, QComboBox:focus, QSpinBox:focus, QPlainTextEdit:focus { border-color: #2f6fed; }
QComboBox::drop-down { border: none; width: 24px; }
QComboBox QAbstractItemView { border: 1px solid #e0e6f0; border-radius: 8px;
    selection-background-color: #eaf1fe; selection-color: #232a35; background: #ffffff; }

/* 滑块 */
QSlider::groove:horizontal { height: 6px; background: #e6eaf2; border-radius: 3px; }
QSlider::sub-page:horizontal { background: #2f6fed; border-radius: 3px; }
QSlider::handle:horizontal { background: #ffffff; border: 2px solid #2f6fed;
    width: 16px; height: 16px; margin: -6px 0; border-radius: 9px; }

/* 进度条 */
QProgressBar { background: #e9edf5; border: none; border-radius: 7px; height: 14px;
    text-align: center; color: #4a5568; font-size: 11px; }
QProgressBar::chunk { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #2f6fed, stop:1 #6f9bf5);
    border-radius: 7px; }

/* 列表与表格 */
QListWidget, QTreeWidget, QTableWidget { background: #ffffff; border: 1px solid #e9edf5;
    border-radius: 12px; outline: none; }
QListWidget::item, QTreeWidget::item { padding: 8px 10px; border-radius: 8px; }
QListWidget::item:selected, QTreeWidget::item:selected { background: #eaf1fe; color: #232a35; }
QListWidget::item:hover, QTreeWidget::item:hover { background: #f3f6fc; }
QHeaderView::section { background: #f6f8fc; border: none; padding: 8px; color: #6b7684; }

/* 标签页 */
QTabWidget::pane { border: 1px solid #e9edf5; border-radius: 12px; background: #ffffff; top: -1px; }
QTabBar::tab { background: transparent; padding: 9px 18px; color: #6b7684; border: none;
    border-bottom: 2px solid transparent; }
QTabBar::tab:selected { color: #2f6fed; border-bottom: 2px solid #2f6fed; font-weight: 600; }
QTabBar::tab:hover { color: #2f6fed; }

/* 滚动条 */
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar::handle:vertical { background: #cdd5e0; border-radius: 5px; min-height: 30px; }
QScrollBar::handle:vertical:hover { background: #b3bdcc; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }
QScrollBar::handle:horizontal { background: #cdd5e0; border-radius: 5px; min-width: 30px; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; }

QCheckBox { spacing: 8px; }
QCheckBox::indicator { width: 18px; height: 18px; border-radius: 5px; border: 1px solid #cdd5e0; background: #fff; }
QCheckBox::indicator:checked { background: #2f6fed; border-color: #2f6fed; }
QGroupBox { border: 1px solid #e9edf5; border-radius: 12px; margin-top: 12px; padding-top: 8px; }
QGroupBox::title { subcontrol-origin: margin; left: 14px; padding: 0 6px; color: #6b7684; }
QToolTip { background: #232a35; color: #ffffff; border: none; padding: 6px 10px; border-radius: 6px; }
)");
}

Card *card(QWidget *parent) {
    return new Card(parent);
}

QPushButton *primaryButton(const QString &text, QWidget *parent) {
    auto *b = new QPushButton(text, parent);
    b->setObjectName("primary");
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

QPushButton *ghostButton(const QString &text, QWidget *parent) {
    auto *b = new QPushButton(text, parent);
    b->setObjectName("ghost");
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

QLabel *titleLabel(const QString &text, QWidget *parent) {
    auto *l = new QLabel(text, parent);
    l->setObjectName("cardTitle");
    return l;
}

QLabel *subtitleLabel(const QString &text, QWidget *parent) {
    auto *l = new QLabel(text, parent);
    l->setObjectName("cardSub");
    l->setWordWrap(true);
    return l;
}

QString humanSize(qint64 bytes) {
    if (bytes < 1024) return QString::number(bytes) + " B";
    double kb = bytes / 1024.0;
    if (kb < 1024) return QString::number(kb, 'f', 1) + " KB";
    double mb = kb / 1024.0;
    if (mb < 1024) return QString::number(mb, 'f', 1) + " MB";
    return QString::number(mb / 1024.0, 'f', 2) + " GB";
}

} // namespace UI