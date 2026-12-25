#include "SeekBar.h"
#include "MainWindow.h"
#include "Theme.h"
#include <QPainter>
#include <QMouseEvent>
#include <QContextMenuEvent>
#include <QToolTip>
#include <algorithm>

SeekBar::SeekBar(QWidget *parent) : QWidget(parent) {
    setObjectName("SeekBar");
    setFixedHeight(14);
    setMouseTracking(true);
}

void SeekBar::setDuration(double duration) {
    m_duration = std::max(0.0, duration);
    update();
}

void SeekBar::setTime(double currentTime) {
    if (!m_isDragging) {
        m_currentTime = std::clamp(currentTime, 0.0, m_duration);
        update();
    }
}

void SeekBar::setCacheRatio(double ratio) {
    m_cacheRatio = std::clamp(ratio, 0.0, 1.0);
    update();
}

void SeekBar::setAbRepeat(double a, double b, bool hasA, bool hasB) {
    m_abA = a;
    m_abB = b;
    m_hasA = hasA;
    m_hasB = hasB;
    update();
}

void SeekBar::setChapters(const QList<double> &chapterTimes) {
    m_chapters = chapterTimes;
    update();
}

void SeekBar::setBookmarks(const QList<double> &bookmarkTimes) {
    m_bookmarks = bookmarkTimes;
    update();
}

void SeekBar::enterEvent(QEnterEvent *event) {
    m_isHovered = true;
    update();
    QWidget::enterEvent(event);
}

void SeekBar::leaveEvent(QEvent *event) {
    m_isHovered = false;
    m_lastHoverSec = -1;
    QToolTip::hideText();
    update();
    QWidget::leaveEvent(event);
}

void SeekBar::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && m_duration > 0 && width() > 0) {
        m_isDragging = true;
        double ratio = std::clamp(event->position().x() / static_cast<double>(width()), 0.0, 1.0);
        m_currentTime = ratio * m_duration;
        QToolTip::showText(event->globalPosition().toPoint(), PetPlayerTheme::formatTime(m_currentTime), this);
        update();
        event->accept();
    }
}

void SeekBar::mouseMoveEvent(QMouseEvent *event) {
    if (m_isDragging && m_duration > 0 && width() > 0) {
        double ratio = std::clamp(event->position().x() / static_cast<double>(width()), 0.0, 1.0);
        m_currentTime = ratio * m_duration;
        int hoverSec = static_cast<int>(m_currentTime);
        if (hoverSec != m_lastHoverSec) {
            m_lastHoverSec = hoverSec;
            QToolTip::showText(event->globalPosition().toPoint(), PetPlayerTheme::formatTime(m_currentTime), this);
        }
        update();
        event->accept();
    } else if (m_duration > 0 && width() > 0) {
        double ratio = std::clamp(event->position().x() / static_cast<double>(width()), 0.0, 1.0);
        double hoverTime = ratio * m_duration;
        int hoverSec = static_cast<int>(hoverTime);
        if (hoverSec != m_lastHoverSec) {
            m_lastHoverSec = hoverSec;
            QToolTip::showText(event->globalPosition().toPoint(), PetPlayerTheme::formatTime(hoverTime), this);
        }
    }
}

void SeekBar::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && m_isDragging) {
        m_isDragging = false;
        seekToEvent(event);
        event->accept();
    }
}

void SeekBar::seekToEvent(QMouseEvent *event) {
    if (m_duration > 0 && width() > 0) {
        double ratio = std::clamp(event->position().x() / static_cast<double>(width()), 0.0, 1.0);
        m_currentTime = ratio * m_duration;
        emit seekRequested(m_currentTime);
        update();
    }
}

void SeekBar::paintEvent(QPaintEvent *event) {
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    int w = width();
    int h = height();
    int barH = m_isHovered ? 6 : 4;
    int barY = (h - barH) / 2;

    // 1. Groove
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#2d2d2d"));
    p.drawRoundedRect(0, barY, w, barH, 2, 2);

    // 2. Buffer gauge
    if (m_cacheRatio > 0.0) {
        int cw = static_cast<int>(w * m_cacheRatio);
        p.setBrush(QColor("#484848"));
        p.drawRoundedRect(0, barY, cw, barH, 2, 2);
    }

    // 3. Played Progress
    if (m_duration > 0.0) {
        double ratio = std::clamp(m_currentTime / m_duration, 0.0, 1.0);
        int pw = static_cast<int>(w * ratio);

        p.setBrush(QColor(m_isHovered ? PetPlayerTheme::ACCENT_BLUE_HOVER : PetPlayerTheme::ACCENT_BLUE));
        p.drawRoundedRect(0, barY, pw, barH, 2, 2);

        // 4. Chapter Marks (subtle light-grey ticks)
        if (!m_chapters.isEmpty()) {
            p.setPen(QPen(QColor(220, 220, 220, 190), 1.0));
            for (double ct : m_chapters) {
                if (ct > 0.0 && ct < m_duration) {
                    int cx = static_cast<int>(w * (ct / m_duration));
                    p.drawLine(cx, barY - 1, cx, barY + barH + 1);
                }
            }
        }

        // 5. Bookmark Ticks (distinct orange ticks)
        if (!m_bookmarks.isEmpty()) {
            p.setPen(QPen(QColor(255, 150, 0), 2.0));
            for (double bt : m_bookmarks) {
                if (bt >= 0.0 && bt <= m_duration) {
                    int bx = static_cast<int>(w * (bt / m_duration));
                    p.drawLine(bx, barY - 2, bx, barY + barH + 2);
                }
            }
        }

        // 6. A-B Repeat Markers
        if (m_hasA) {
            int ax = static_cast<int>(w * (m_abA / m_duration));
            p.setPen(QPen(QColor(PetPlayerTheme::ACCENT_YELLOW), 2.0));
            p.drawLine(ax, barY - 2, ax, barY + barH + 2);
        }
        if (m_hasB) {
            int bx = static_cast<int>(w * (m_abB / m_duration));
            p.setPen(QPen(QColor(PetPlayerTheme::ACCENT_YELLOW), 2.0));
            p.drawLine(bx, barY - 2, bx, barY + barH + 2);
        }

        // 7. Scrubber Thumb
        if (m_isHovered || m_isDragging) {
            p.setPen(QPen(QColor("#aaaaaa"), 1.0));
            p.setBrush(QColor("#ffffff"));
            int radius = m_isDragging ? 5 : 4;
            p.drawEllipse(QPoint(pw, h / 2), radius, radius);
        }
    }
}

void SeekBar::contextMenuEvent(QContextMenuEvent *event) {
    if (auto *mw = qobject_cast<MainWindow*>(window())) {
        mw->showContextMenu(event->globalPos());
        event->accept();
    }
}
