#include "VideoWidget.h"
#include <QMouseEvent>
#include <QWheelEvent>
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QWindow>

VideoWidget::VideoWidget(QWidget *parent) : QWidget(parent) {
    setObjectName("VideoWidget");
    setAttribute(Qt::WA_NativeWindow, true);
    setAttribute(Qt::WA_PaintOnScreen, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setMouseTracking(true);
    setAcceptDrops(true);

    m_clickTimer = new QTimer(this);
    m_clickTimer->setSingleShot(true);
    m_clickTimer->setInterval(220);
    connect(m_clickTimer, &QTimer::timeout, this, &VideoWidget::handleSingleClick);

    setCursor(Qt::ArrowCursor);
}

intptr_t VideoWidget::getSurfaceWinId() const {
    return static_cast<intptr_t>(winId());
}

void VideoWidget::mousePressEvent(QMouseEvent *event) {
    emit userActivityDetected();
    m_lastClickGlobalPos = event->globalPosition().toPoint();
    if (event->button() == Qt::LeftButton) {
        if (QWidget *topWin = window()) {
            QPoint winPt = topWin->mapFromGlobal(event->globalPosition().toPoint());
            int b = 8;
            if (winPt.x() < b || winPt.x() > topWin->width() - b ||
                winPt.y() < b || winPt.y() > topWin->height() - b) {
                event->ignore();
                return;
            }
        }
        m_isDragging = false;
        if (QWidget *topWin = window()) {
            m_dragStartPos = event->globalPosition().toPoint() - topWin->pos();
        }
        if (!m_clickTimer->isActive()) {
            m_clickTimer->start();
        }
    }
    event->accept();
}

void VideoWidget::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        if (m_isDragging) {
            m_isDragging = false;
            m_clickTimer->stop();
            event->accept();
            return;
        }
        event->accept();
    } else if (event->button() == Qt::MiddleButton) {
        emit middleClicked();
        event->accept();
    } else if (event->button() == Qt::RightButton) {
        emit contextMenuRequested(event->globalPosition().toPoint());
        event->accept();
    } else {
        event->ignore();
    }
}

void VideoWidget::mouseDoubleClickEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        m_clickTimer->stop();
        m_isDragging = false;
        emit doubleClicked();
        event->accept();
    }
}

void VideoWidget::handleSingleClick() {
    if (!m_isDragging) {
        emit singleClicked();
    }
}

void VideoWidget::wheelEvent(QWheelEvent *event) {
    emit userActivityDetected();
    int delta = event->angleDelta().y();
    if (delta > 0) {
        emit wheelVolumeChanged(2);
    } else if (delta < 0) {
        emit wheelVolumeChanged(-2);
    }
    event->accept();
}

void VideoWidget::mouseMoveEvent(QMouseEvent *event) {
    emit userActivityDetected();
    if (m_vrActive && (event->buttons() & Qt::LeftButton)) {
        QPoint curPos = event->globalPosition().toPoint();
        int dx = curPos.x() - m_lastClickGlobalPos.x();
        int dy = curPos.y() - m_lastClickGlobalPos.y();
        m_lastClickGlobalPos = curPos;
        m_clickTimer->stop();
        emit vrDragDelta(dx, dy);
        event->accept();
        return;
    }
    if (!(event->buttons() & Qt::LeftButton)) {
        if (QWidget *topWin = window()) {
            QPoint winPt = topWin->mapFromGlobal(event->globalPosition().toPoint());
            int b = 8;
            if (winPt.x() < b || winPt.x() > topWin->width() - b ||
                winPt.y() < b || winPt.y() > topWin->height() - b) {
                event->ignore();
                return;
            }
        }
        setCursor(Qt::ArrowCursor);
    }
    if (event->buttons() & Qt::LeftButton) {
        if ((event->globalPosition().toPoint() - m_lastClickGlobalPos).manhattanLength() > 5) {
            QWidget *topWin = window();
            if (topWin && !topWin->isMaximized() && !topWin->isFullScreen()) {
                m_isDragging = true;
                m_clickTimer->stop();
                topWin->move(event->globalPosition().toPoint() - m_dragStartPos);
            }
        }
    }
    event->accept();
}

void VideoWidget::enterEvent(QEnterEvent *event) {
    emit userActivityDetected();
    setCursor(Qt::ArrowCursor);
    QWidget::enterEvent(event);
}

void VideoWidget::contextMenuEvent(QContextMenuEvent *event) {
    emit contextMenuRequested(event->globalPos());
    event->accept();
}

void VideoWidget::dragEnterEvent(QDragEnterEvent *event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void VideoWidget::dropEvent(QDropEvent *event) {
    const auto urls = event->mimeData()->urls();
    QStringList files;
    for (const auto &u : urls) {
        if (u.isLocalFile()) files.append(u.toLocalFile());
    }
    if (!files.isEmpty()) {
        emit filesDropped(files);
        event->acceptProposedAction();
    }
}
