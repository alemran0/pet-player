#pragma once

#include <QWidget>
#include <QTimer>
#include <QPoint>

class VideoWidget : public QWidget {
    Q_OBJECT
public:
    explicit VideoWidget(QWidget *parent = nullptr);

    intptr_t getSurfaceWinId() const;
    void setVrActive(bool active) { m_vrActive = active; }
    bool isVrActive() const { return m_vrActive; }

signals:
    void singleClicked();
    void doubleClicked();
    void middleClicked();
    void contextMenuRequested(const QPoint &globalPos);
    void wheelVolumeChanged(int delta);
    void vrDragDelta(int dx, int dy);
    void userActivityDetected();
    void filesDropped(const QStringList &files);

protected:
    QPaintEngine *paintEngine() const override { return nullptr; }
    void paintEvent(QPaintEvent *event) override { Q_UNUSED(event); }
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private slots:
    void handleSingleClick();

private:
    QTimer *m_clickTimer = nullptr;
    QPoint m_lastClickGlobalPos;
    QPoint m_dragStartPos;
    bool m_isDragging = false;
    bool m_vrActive = false;
};
