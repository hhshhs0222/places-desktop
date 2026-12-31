#pragma once
#include <QMainWindow>
#include <QPoint>
#include "core/Minecraft.h"

class QStackedWidget;
class QButtonGroup;
class HomePage;
class QLabel;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    Minecraft *mc() { return m_mc; }
    void gotoPage(int index);
    HomePage *home() { return m_home; }
    void refreshAccountChip();

protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    bool eventFilter(QObject *obj, QEvent *e) override;

private:
    QWidget *buildTitleBar();
    QWidget *buildSidebar();

    Minecraft *m_mc;
    QStackedWidget *m_stack;
    QButtonGroup *m_navGroup;
    HomePage *m_home;
    QWidget *m_chip = nullptr;
    QLabel *m_chipName; QLabel *m_chipType;
    QPoint m_dragPos;
    bool m_dragging = false;
    int m_titleHeight = 44;
};