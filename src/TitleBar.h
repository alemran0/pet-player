#pragma once

#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QPoint>
#include <QPainter>

class PinButton : public QPushButton {
    Q_OBJECT
public:
    explicit PinButton(QWidget *parent = nullptr) : QPushButton(parent) {
        setObjectName("TitleBtn");
        setToolTip("Always On Top: OFF (Ctrl+T)");
        setFixedSize(32, 28);
    }

    void setPinned(bool pinned) {
        m_isPinned = pinned;
        setToolTip(pinned ? "Always On Top: ON (Ctrl+T)" : "Always On Top: OFF (Ctrl+T)");
        update();
    }

    bool isPinned() const { return m_isPinned; }

protected:
    void paintEvent(QPaintEvent *event) override {
        Q_UNUSED(event);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        if (underMouse()) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#3c3c3c"));
            p.drawRect(rect());
        }

        int cx = width() / 2;
        int cy = height() / 2;

        QColor pinColor = m_isPinned ? QColor("#1e90ff") : (underMouse() ? QColor("#ffffff") : QColor("#aaaaaa"));

        p.save();
        p.translate(cx, cy);

        if (m_isPinned) {
            // Pinned: needle down
            p.setPen(QPen(pinColor, 1.5));
            p.setBrush(pinColor);
            p.drawRoundedRect(-4, -6, 8, 3, 1, 1);
            p.drawRect(-2, -3, 4, 4);
            p.setPen(QPen(pinColor, 1.5));
            p.drawLine(0, 1, 0, 7);
        } else {
            // Unpinned: tilted 45 degrees
            p.rotate(-45);
            p.setPen(QPen(pinColor, 1.5));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(-4, -6, 8, 3, 1, 1);
            p.setBrush(pinColor);
            p.drawRect(-2, -3, 4, 4);
            p.setPen(QPen(pinColor, 1.5));
            p.drawLine(0, 1, 0, 7);
        }

        p.restore();
    }

private:
    bool m_isPinned = false;
};

class TitleBar : public QFrame {
    Q_OBJECT
public:
    explicit TitleBar(QWidget *parent = nullptr);

    void setTitle(const QString &title);
    void setPinned(bool pinned);

signals:
    void menuRequested(const QPoint &globalPos);
    void middleClicked();
    void pinToggled(bool isPinned);
    void minimizeRequested();
    void maximizeRequested();
    void closeRequested();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    QLabel *m_lblTitle = nullptr;
    PinButton *m_btnPin = nullptr;
    QPushButton *m_btnMin = nullptr;
    QPushButton *m_btnMax = nullptr;
    QPushButton *m_btnClose = nullptr;

    bool m_isPinned = false;
    QPoint m_dragPos;
    QPoint m_pressPos;
    bool m_isDragging = false;
};

