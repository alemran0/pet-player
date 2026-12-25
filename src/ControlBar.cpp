#include "ControlBar.h"
#include "MainWindow.h"
#include "Theme.h"
#include <QHBoxLayout>
#include <QWheelEvent>
#include <QMouseEvent>
#include <QContextMenuEvent>
#include <QPainter>
#include <QFontDatabase>

ControlBar::ControlBar(QWidget *parent) : QFrame(parent) {
    setObjectName("ControlBar");
    setFixedHeight(50);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(8, 2, 8, 2);
    layout->setSpacing(4);

    // 1. Play / Pause
    m_btnPlay = new QPushButton("▶", this);
    m_btnPlay->setObjectName("ControlBtn");
    m_btnPlay->setToolTip("Play/Pause (Space)");
    connect(m_btnPlay, &QPushButton::clicked, this, &ControlBar::playPauseClicked);
    layout->addWidget(m_btnPlay);

    // 2. Stop
    m_btnStop = new QPushButton("■", this);
    m_btnStop->setObjectName("ControlBtn");
    m_btnStop->setToolTip("Stop (Ctrl+Space)");
    connect(m_btnStop, &QPushButton::clicked, this, &ControlBar::stopClicked);
    layout->addWidget(m_btnStop);

    // 3. Prev (Left-click: -10s, Right-click: Previous video)
    m_btnPrev = new QPushButton("|<", this);
    m_btnPrev->setObjectName("ControlBtn");
    m_btnPrev->setToolTip("Left-click: Skip back 10s | Right-click: Previous video (Page Up)");
    connect(m_btnPrev, &QPushButton::clicked, this, [this]() {
        emit skipRequested(-10.0);
    });
    m_btnPrev->installEventFilter(this);
    layout->addWidget(m_btnPrev);

    // 4. Next (Left-click: +10s, Right-click: Next video)
    m_btnNext = new QPushButton(">|", this);
    m_btnNext->setObjectName("ControlBtn");
    m_btnNext->setToolTip("Left-click: Skip forward 10s | Right-click: Next video (Page Down)");
    connect(m_btnNext, &QPushButton::clicked, this, [this]() {
        emit skipRequested(10.0);
    });
    m_btnNext->installEventFilter(this);
    layout->addWidget(m_btnNext);

    // 5. Open / Eject
    m_btnOpen = new QPushButton("⏏", this);
    m_btnOpen->setObjectName("ControlBtn");
    m_btnOpen->setToolTip("Open File... (Ctrl+O)");
    connect(m_btnOpen, &QPushButton::clicked, this, &ControlBar::openClicked);
    layout->addWidget(m_btnOpen);

    // 6. Time Display
    m_lblTime = new QLabel("00:00 / 00:00", this);
    m_lblTime->setObjectName("TimeLabel");
    QFont timeFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    timeFont.setPixelSize(11);
    m_lblTime->setFont(timeFont);
    m_lblTime->setAlignment(Qt::AlignCenter);
    m_lblTime->setTextFormat(Qt::PlainText);
    m_lblTime->setWordWrap(false);
    m_lblTime->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    m_lblTime->setToolTip("Click to toggle remaining time");
    m_lblTime->setCursor(Qt::PointingHandCursor);
    m_lblTime->installEventFilter(this);
    m_lblTime->setFixedWidth(QFontMetrics(timeFont).horizontalAdvance("00:00 / 00:00") + 20);
    layout->addWidget(m_lblTime);

    // 6b. Decoding and Codec Badges
    m_badgeHw = new QPushButton("S/W", this);
    m_badgeHw->setObjectName("BadgeBtn");
    m_badgeHw->setCheckable(true);
    m_badgeHw->setToolTip("Hardware / Software Decoding (Click to toggle)");
    connect(m_badgeHw, &QPushButton::clicked, this, &ControlBar::hwDecClicked);
    layout->addWidget(m_badgeHw);

    m_badgeVideo = new QLabel(this);
    m_badgeVideo->setObjectName("BadgeLabel");
    m_badgeVideo->setToolTip("Video Codec");
    m_badgeVideo->setVisible(false);
    layout->addWidget(m_badgeVideo);

    m_badgeAudio = new QLabel(this);
    m_badgeAudio->setObjectName("BadgeLabel");
    m_badgeAudio->setToolTip("Audio Codec");
    m_badgeAudio->setVisible(false);
    layout->addWidget(m_badgeAudio);

    layout->addStretch(1);

    // 7. Volume
    m_btnVolume = new QPushButton(this);
    m_btnVolume->setObjectName("ControlBtn");
    m_btnVolume->setToolTip("Mute / Unmute (M)");
    updateVolumeIcon(false);
    connect(m_btnVolume, &QPushButton::clicked, this, &ControlBar::muteToggled);
    layout->addWidget(m_btnVolume);

    m_sliderVolume = new QSlider(Qt::Horizontal, this);
    m_sliderVolume->setObjectName("VolumeSlider");
    m_sliderVolume->setRange(0, 200);
    m_sliderVolume->setValue(100);
    m_sliderVolume->setFixedWidth(70);
    connect(m_sliderVolume, &QSlider::valueChanged, [this](int v) {
        emit volumeChanged(static_cast<double>(v));
    });
    layout->addWidget(m_sliderVolume);

    // 7b. 360° VR Button
    m_btn360 = new QPushButton("360°", this);
    m_btn360->setObjectName("ControlBtnCheckable");
    m_btn360->setCheckable(true);
    m_btn360->setToolTip("360° VR Video Mode");
    connect(m_btn360, &QPushButton::clicked, this, &ControlBar::vr360Clicked);
    layout->addWidget(m_btn360);

    // 7c. 3D Stereo Button
    m_btn3D = new QPushButton("3D", this);
    m_btn3D->setObjectName("ControlBtnCheckable");
    m_btn3D->setCheckable(true);
    m_btn3D->setToolTip("3D Video Mode (Click: Toggle 3D, Right-click: 3D Options)");
    connect(m_btn3D, &QPushButton::clicked, this, &ControlBar::stereo3dClicked);
    m_btn3D->setContextMenuPolicy(Qt::CustomContextMenu);
    m_btn3D->installEventFilter(this);
    connect(m_btn3D, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        emit stereo3dMenuRequested(m_btn3D->mapTo(this, pos));
    });
    layout->addWidget(m_btn3D);

    // 7d. Subtitles Search Button
    m_btnSub = new QPushButton(this);
    m_btnSub->setObjectName("ControlBtn");
    m_btnSub->setToolTip("Online Subtitles... (Ctrl+Alt+O)");
    {
        QPixmap px(32, 32);
        px.fill(Qt::transparent);
        QPainter p(&px);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor(220, 220, 220), 2.8, Qt::SolidLine, Qt::RoundCap));
        p.drawEllipse(QRectF(6, 6, 13, 13));
        p.drawLine(QPointF(17.2, 17.2), QPointF(25.5, 25.5));
        p.end();
        m_btnSub->setIcon(QIcon(px));
        m_btnSub->setIconSize(QSize(16, 16));
    }
    connect(m_btnSub, &QPushButton::clicked, this, &ControlBar::subtitlesClicked);
    layout->addWidget(m_btnSub);

    // 7e. Select Stream (Audio Tracks & Subtitles)
    m_btnStream = new QPushButton(this);
    m_btnStream->setObjectName("ControlBtn");
    m_btnStream->setToolTip("Select stream");
    {
        QPixmap px(20, 20);
        px.fill(Qt::transparent);
        QPainter p(&px);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor(210, 210, 210), 1.6));
        p.drawRoundedRect(2, 2, 16, 11, 1, 1);
        p.drawLine(10, 13, 10, 16);
        p.drawLine(6, 16, 14, 16);
        p.end();
        m_btnStream->setIcon(QIcon(px));
        m_btnStream->setIconSize(QSize(18, 18));
    }
    connect(m_btnStream, &QPushButton::clicked, this, &ControlBar::streamSelectorClicked);
    layout->addWidget(m_btnStream);

    // 8. F7 Control Panel
    m_btnCp = new QPushButton("⚙", this);
    m_btnCp->setObjectName("ControlBtn");
    m_btnCp->setToolTip("Control Panel (F7)");
    connect(m_btnCp, &QPushButton::clicked, this, &ControlBar::controlPanelToggled);
    layout->addWidget(m_btnCp);

    // 9. F8 Playlist
    m_btnPlaylist = new QPushButton("☰", this);
    m_btnPlaylist->setObjectName("ControlBtn");
    m_btnPlaylist->setToolTip("Playlist (F8)");
    connect(m_btnPlaylist, &QPushButton::clicked, this, &ControlBar::playlistToggled);
    layout->addWidget(m_btnPlaylist);

    // 11. Fullscreen
    m_btnFs = new QPushButton(this);
    m_btnFs->setObjectName("ControlBtn");
    m_btnFs->setToolTip("Fullscreen (Enter)");
    {
        QPixmap px(32, 32);
        px.fill(Qt::transparent);
        QPainter p(&px);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor(220, 220, 220), 2.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        // Top-left
        p.drawPolyline(QPolygonF({QPointF(6, 13), QPointF(6, 6), QPointF(13, 6)}));
        // Top-right
        p.drawPolyline(QPolygonF({QPointF(19, 6), QPointF(26, 6), QPointF(26, 13)}));
        // Bottom-left
        p.drawPolyline(QPolygonF({QPointF(6, 19), QPointF(6, 26), QPointF(13, 26)}));
        // Bottom-right
        p.drawPolyline(QPolygonF({QPointF(19, 26), QPointF(26, 26), QPointF(26, 19)}));
        p.end();
        m_btnFs->setIcon(QIcon(px));
        m_btnFs->setIconSize(QSize(16, 16));
    }
    connect(m_btnFs, &QPushButton::clicked, this, &ControlBar::fullscreenToggled);
    layout->addWidget(m_btnFs);

    const auto buttons = findChildren<QAbstractButton*>();
    for (auto *btn : buttons) {
        btn->setFocusPolicy(Qt::TabFocus);
    }
    m_sliderVolume->setFocusPolicy(Qt::TabFocus);
}

void ControlBar::setPlayingState(bool isPlaying) {
    m_btnPlay->setText(isPlaying ? "❚❚" : "▶");
}

void ControlBar::setTime(double currentTime, double duration) {
    m_currentTime = currentTime;
    m_duration = duration;
    updateTimeLabel();
}

void ControlBar::updateTimeLabel() {
    QFont timeFont = m_lblTime->font();
    QFontMetrics fm(timeFont);
    QString plainText;
    if (m_duration <= 0.0) {
        if (m_currentTime > 0.0) {
            m_lblTime->setTextFormat(Qt::RichText);
            QString cur = PetPlayerTheme::formatTime(m_currentTime);
            m_lblTime->setText(QString("<span style='white-space:nowrap;'>%1 / <span style='color:#00E676;font-weight:bold;'>LIVE</span></span>").arg(cur));
            int needed = fm.horizontalAdvance(cur + " / LIVE") + 20;
            if (m_lblTime->width() != needed) m_lblTime->setFixedWidth(needed);
            return;
        }
        plainText = "00:00 / 00:00";
    } else if (m_showRemaining) {
        double rem = std::max(0.0, m_duration - m_currentTime);
        plainText = QString("-%1 / %2")
            .arg(PetPlayerTheme::formatTime(rem))
            .arg(PetPlayerTheme::formatTime(m_duration));
    } else {
        plainText = QString("%1 / %2")
            .arg(PetPlayerTheme::formatTime(m_currentTime))
            .arg(PetPlayerTheme::formatTime(m_duration));
    }
    m_lblTime->setTextFormat(Qt::PlainText);
    m_lblTime->setText(plainText);
    int needed = fm.horizontalAdvance(plainText) + 20;
    if (m_lblTime->minimumWidth() != needed || m_lblTime->maximumWidth() != needed) {
        m_lblTime->setFixedWidth(needed);
    }
}

void ControlBar::updateVolumeIcon(bool muted) {
    m_isMuted = muted;
    QPixmap px(32, 32);
    px.fill(Qt::transparent);
    QPainter p(&px);
    p.setRenderHint(QPainter::Antialiasing);
    QColor col(220, 220, 220);
    p.setPen(Qt::NoPen);
    p.setBrush(col);
    QPolygonF speaker;
    speaker << QPointF(5, 12) << QPointF(10, 12) << QPointF(16, 7)
            << QPointF(16, 25) << QPointF(10, 20) << QPointF(5, 20);
    p.drawPolygon(speaker);

    if (muted) {
        p.setPen(QPen(QColor(255, 92, 92), 2.8, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(20, 12), QPointF(27, 20));
        p.drawLine(QPointF(27, 12), QPointF(20, 20));
    } else {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(col, 2.4, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(QRectF(14, 11, 10, 10), -50 * 16, 100 * 16);
        p.drawArc(QRectF(13, 7, 16, 18), -50 * 16, 100 * 16);
    }
    p.end();
    m_btnVolume->setIcon(QIcon(px));
    m_btnVolume->setIconSize(QSize(18, 18));
}

void ControlBar::setVolume(double volume) {
    m_sliderVolume->blockSignals(true);
    m_sliderVolume->setValue(static_cast<int>(volume));
    m_sliderVolume->blockSignals(false);
}

void ControlBar::setMaxVolume(int maxVol) {
    m_maxVolume = std::max(100, maxVol);
    m_sliderVolume->setRange(0, m_maxVolume);
}

void ControlBar::setMuted(bool muted) {
    updateVolumeIcon(muted);
}

void ControlBar::setHwDecState(bool isHw) {
    m_badgeHw->setText(isHw ? "H/W" : "S/W");
    m_badgeHw->setChecked(isHw);
    m_badgeHw->setToolTip(isHw ? "Hardware Decoding: Active (Click to switch to S/W)"
                               : "Software Decoding: Active (Click to switch to H/W)");
}

void ControlBar::setVideoCodec(const QString &codec) {
    if (codec.trimmed().isEmpty()) {
        m_badgeVideo->setVisible(false);
    } else {
        QString c = codec.trimmed().toUpper();
        if (c == "H264") c = "AVC1";
        else if (c == "H265") c = "HEVC";
        m_badgeVideo->setText(c);
        m_badgeVideo->setToolTip(QString("Video Codec: %1").arg(c));
        m_badgeVideo->setVisible(true);
    }
}

void ControlBar::setAudioCodec(const QString &codec) {
    if (codec.trimmed().isEmpty()) {
        m_badgeAudio->setVisible(false);
    } else {
        QString c = codec.trimmed().toUpper();
        m_badgeAudio->setText(c);
        m_badgeAudio->setToolTip(QString("Audio Codec: %1").arg(c));
        m_badgeAudio->setVisible(true);
    }
}

void ControlBar::set360Active(bool active) {
    m_btn360->setChecked(active);
}

void ControlBar::set3dActive(bool active) {
    m_btn3D->setChecked(active);
}

void ControlBar::wheelEvent(QWheelEvent *event) {
    int delta = event->angleDelta().y();
    if (delta > 0) {
        m_sliderVolume->setValue(std::min(m_maxVolume, m_sliderVolume->value() + 2));
    } else if (delta < 0) {
        m_sliderVolume->setValue(std::max(0, m_sliderVolume->value() - 2));
    }
    event->accept();
}

bool ControlBar::eventFilter(QObject *obj, QEvent *event) {
    if (obj == m_lblTime && event->type() == QEvent::MouseButtonPress) {
        m_showRemaining = !m_showRemaining;
        updateTimeLabel();
        return true;
    }
    if (obj == m_btnPrev || obj == m_btnNext) {
        auto *btn = static_cast<QPushButton*>(obj);
        if (event->type() == QEvent::MouseButtonPress) {
            auto *me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::RightButton) {
                event->accept();
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            auto *me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::RightButton) {
                event->accept();
                if (btn->rect().contains(me->position().toPoint())) {
                    if (obj == m_btnPrev) emit prevClicked();
                    else emit nextClicked();
                }
                return true;
            }
        } else if (event->type() == QEvent::ContextMenu) {
            auto *ce = static_cast<QContextMenuEvent*>(event);
            ce->accept();
            if (ce->reason() == QContextMenuEvent::Keyboard) {
                if (obj == m_btnPrev) emit prevClicked();
                else emit nextClicked();
            }
            return true;
        }
    } else if (obj == m_btn3D) {
        if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonRelease) {
            auto *me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::RightButton) {
                event->accept();
                if (event->type() == QEvent::MouseButtonRelease && m_btn3D->rect().contains(me->position().toPoint())) {
                    emit stereo3dMenuRequested(m_btn3D->mapTo(this, me->position().toPoint()));
                }
                return true;
            }
        } else if (event->type() == QEvent::ContextMenu) {
            auto *ce = static_cast<QContextMenuEvent*>(event);
            ce->accept();
            if (ce->reason() == QContextMenuEvent::Keyboard) {
                emit stereo3dMenuRequested(m_btn3D->mapTo(this, ce->pos()));
            }
            return true;
        }
    }
    return QFrame::eventFilter(obj, event);
}

void ControlBar::contextMenuEvent(QContextMenuEvent *event) {
    if (auto *mw = qobject_cast<MainWindow*>(window())) {
        mw->showContextMenu(event->globalPos());
        event->accept();
    }
}

void ControlBar::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        m_pressPos = event->globalPosition().toPoint();
        m_isDragging = false;
        if (QWidget *w = window()) {
            m_dragPos = event->globalPosition().toPoint() - w->pos();
        }
        event->accept();
        return;
    }
    QFrame::mousePressEvent(event);
}

void ControlBar::mouseMoveEvent(QMouseEvent *event) {
    if ((event->buttons() & Qt::LeftButton) && !m_pressPos.isNull()) {
        if ((event->globalPosition().toPoint() - m_pressPos).manhattanLength() > 5) {
            m_isDragging = true;
            if (QWidget *w = window()) {
                if (!w->isMaximized() && !w->isFullScreen()) {
                    w->move(event->globalPosition().toPoint() - m_dragPos);
                }
            }
        }
        event->accept();
        return;
    }
    QFrame::mouseMoveEvent(event);
}

void ControlBar::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        m_isDragging = false;
        m_pressPos = QPoint();
        event->accept();
        return;
    }
    QFrame::mouseReleaseEvent(event);
}

