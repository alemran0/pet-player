#pragma once

#include <QMenu>

class MainWindow;

class ContextMenu : public QMenu {
    Q_OBJECT
public:
    explicit ContextMenu(MainWindow *mw, QWidget *parent = nullptr);
    void populate3dMenu(QMenu *menu);

private:
    void buildMenu();
    MainWindow *m_mw = nullptr;
};

