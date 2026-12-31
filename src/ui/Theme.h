#pragma once
#include <QString>
#include <QFrame>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>
#include <QLayout>

// 白色圆角卡片容器，转发布局方法
class Card : public QFrame {
public:
    explicit Card(QWidget *parent = nullptr);
    void addWidget(QWidget *w) { m_lay->addWidget(w); }
    void addLayout(QLayout *l) { m_lay->addLayout(l); }
    void addStretch(int s = 0) { m_lay->addStretch(s); }
    QVBoxLayout *layout() const { return m_lay; }
private:
    QVBoxLayout *m_lay;
};

namespace UI {
    QString styleSheet();
    Card *card(QWidget *parent = nullptr);          // 白色圆角卡片容器
    QPushButton *primaryButton(const QString &text, QWidget *parent = nullptr);
    QPushButton *ghostButton(const QString &text, QWidget *parent = nullptr);
    QLabel *titleLabel(const QString &text, QWidget *parent = nullptr);
    QLabel *subtitleLabel(const QString &text, QWidget *parent = nullptr);
    QString humanSize(qint64 bytes);
}