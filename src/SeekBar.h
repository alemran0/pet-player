#pragma once

#include <QWidget>
#include <QList>

class SeekBar : public QWidget {
    Q_OBJECT
public:
    explicit SeekBar(QWidget *parent = nullptr);

    void setDuration(double duration);
    void setTime(double currentTime);
    void setCacheRatio(double ratio);
    void setAbRepeat(double a, double b, bool hasA, bool hasB);
    void setChapters(const QList<double> &chapterTimes);
    void setBookmarks(const QList<double> &bookmarkTimes);

signals:
    void seekRequested(double seconds);

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    void seekToEvent(QMouseEvent *event);

    double m_duration = 0.0;
    double m_currentTime = 0.0;
    double m_cacheRatio = 0.0;
    bool m_isDragging = false;
    bool m_isHovered = false;

    double m_abA = 0.0;
    double m_abB = 0.0;
    bool m_hasA = false;
    bool m_hasB = false;

    QList<double> m_chapters;
    QList<double> m_bookmarks;
    int m_lastHoverSec = -1;
};

