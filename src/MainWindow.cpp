#include "MainWindow.h"
#include "MpvController.h"
#include <iostream>
#include "TitleBar.h"
#include "VideoWidget.h"
#include "SeekBar.h"
#include "ControlBar.h"
#include "ControlPanelF7.h"
#include "PlaylistWindowF8.h"
#include "PreferencesDialogF5.h"
#include "ContextMenu.h"
#include "Dialogs.h"
#include "Theme.h"
#include "IdlePlaceholder.h"
#include "M3uParser.h"

#include <QVBoxLayout>
#include <QMouseEvent>
#include <QContextMenuEvent>
#include <QDateTime>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QFileDialog>
#include <QMenu>
#include <QPainter>
#include <QShortcut>
#include <QKeySequence>
#include <QMessageBox>
#include <QStandardPaths>
#include <QDir>
#include <QCollator>
#include <QSet>
#include <QApplication>
#include <QClipboard>
#include <QScreen>
#include <QProcess>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QCloseEvent>
#include <QResizeEvent>
#include <QShowEvent>
#include <QEvent>
#include <QWindow>
#include <QUuid>
#include <algorithm>
#include <cstdio>
#include <unistd.h>

#include <X11/Xlib.h>
#include <X11/Xatom.h>
#undef None
#undef KeyPress
#undef KeyRelease
#undef FocusIn
#undef FocusOut
#undef FontChange
#undef Cursor
#undef Status
#undef Bool

static void triggerSystemShutdown() {
    if (!QProcess::startDetached("systemctl", {"poweroff"})) {
        if (!QProcess::startDetached("dbus-send", {"--system", "--dest=org.freedesktop.login1", "/org/freedesktop/login1", "org.freedesktop.login1.Manager.PowerOff", "boolean:true"})) {
            QProcess::startDetached("shutdown", {"-h", "now"});
        }
    }
}

MainWindow::MainWindow(const QString &initialFile, QWidget *parent)
    : QWidget(parent)
{
    setObjectName("MainWindow");
    setWindowTitle("Pet Player");
    setMinimumSize(320, 200);
    setAcceptDrops(true);
    setWindowFlags(Qt::FramelessWindowHint | Qt::Window);
    setStyleSheet(PetPlayerTheme::STYLESHEET);
    setMouseTracking(true);

    setupUi();
    setupShortcuts();
    applyPreferences();

    QSettings s("PetPlayerLinux", "PetPlayer");
    bool rememberSize = s.value("general/rememberSize", true).toBool();
    QByteArray geom = s.value("window/geometry").toByteArray();
    if (rememberSize && !geom.isEmpty()) {
        restoreGeometry(geom);
    } else {
        resizeTo480p();
    }
    if (s.contains("audio/lastVolume")) {
        double lastVol = s.value("audio/lastVolume", 100.0).toDouble();
        m_mpv->setVolume(lastVol);
        m_controlBar->setVolume(lastVol);
    }
    if (s.value("general/alwaysOnTop", false).toBool()) {
        setAlwaysOnTop(true);
    }

    m_autohideTimer = new QTimer(this);
    m_autohideTimer->setInterval(2500);
    connect(m_autohideTimer, &QTimer::timeout, this, &MainWindow::hideControlsInFullscreen);

    m_sleepTimer = new QTimer(this);
    m_sleepTimer->setSingleShot(true);
    connect(m_sleepTimer, &QTimer::timeout, [this]() {
        startShutdownCountdown(m_sleepAction);
    });

    if (!initialFile.isEmpty()) {
        QTimer::singleShot(50, this, [this, initialFile]() {
            playFile(initialFile);
        });
    } else {
        if (m_idlePlaceholder) {
            m_idlePlaceholder->show();
            m_idlePlaceholder->raise();
        }
    }
}

MainWindow::~MainWindow() {
    delete m_panelF7;
    delete m_playlistF8;
    delete m_prefF5;
    delete m_recordDlg;
    delete m_bookmarkDlg;
    delete m_mpv;
}

void MainWindow::closeEvent(QCloseEvent *event) {
    if (m_closing) {
        QWidget::closeEvent(event);
        return;
    }
    m_closing = true;

    if (m_autohideTimer) m_autohideTimer->stop();
    if (m_sleepTimer) m_sleepTimer->stop();
    if (m_dimTimer) m_dimTimer->stop();

    QSettings s("PetPlayerLinux", "PetPlayer");
    if (s.value("general/rememberSize", true).toBool() && !isMaximized() && !m_isFullscreen && !isFullScreen() && !m_isBorderlessFullscreen) {
        s.setValue("window/geometry", saveGeometry());
    }
    bool timedOut = false;
    if (m_mpv) {
        s.setValue("audio/lastVolume", m_mpv->getVolume());
        if (m_mpv->isRecording()) {
            m_mpv->stopRecording();
        }
    }
    s.sync();

    // Shut down libmpv while VideoWidget's X11 window is still mapped and valid.
    // Unmapping/destroying wid before mpv_terminate_destroy causes Mesa DRI3
    // (xcb_wait_for_special_event) to deadlock or trigger BadWindow crashes.
    if (m_mpv) {
        m_mpv->shutdown();
        timedOut = m_mpv->didShutdownTimeOut();
    }

    if (m_panelF7) m_panelF7->close();
    if (m_playlistF8) m_playlistF8->close();
    if (m_prefF5) m_prefF5->close();
    if (m_recordDlg) m_recordDlg->close();
    if (m_bookmarkDlg) m_bookmarkDlg->close();
    QApplication::closeAllWindows();

    QWidget::closeEvent(event);
    if (timedOut) {
        std::fflush(nullptr);
        _exit(0);
    }
    QCoreApplication::quit();
}

void MainWindow::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    updateLayout();
    if (!m_closing && m_mpv && !m_mpv->isShutDown() && m_videoWidget) {
        m_mpv->setWindowId(m_videoWidget->getSurfaceWinId());
    }
    if (m_idlePlaceholder && m_idlePlaceholder->isVisible()) {
        m_idlePlaceholder->raise();
        m_idlePlaceholder->update();
    }
}

void MainWindow::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    updateLayout();
}

void MainWindow::resizeTo480p() {
    const int titleH = 30;
    const int bottomH = 64;
    int w = 854;
    int h = 480 + titleH + bottomH;
    QScreen *sc = QGuiApplication::primaryScreen();
    if (sc) {
        QRect avail = sc->availableGeometry();
        int x = avail.x() + (avail.width() - w) / 2;
        int y = avail.y() + (avail.height() - h) / 2;
        setGeometry(x, y, w, h);
    } else {
        resize(w, h);
    }
}

void MainWindow::installRecursiveEventFilter(QWidget *w) {
    if (!w) return;
    w->setMouseTracking(true);
    w->installEventFilter(this);
    const auto children = w->findChildren<QWidget*>();
    for (QWidget *child : children) {
        child->setMouseTracking(true);
        child->installEventFilter(this);
    }
}

void MainWindow::onVideoDimensionsChanged(int vw, int vh) {
    if (vw <= 0 || vh <= 0 || m_isFullscreen || isMaximized()) return;
    if (m_mpv && m_mpv->getCurrentFile().isEmpty()) return;

    m_pendingVideoWidth = vw;
    m_pendingVideoHeight = vh;
    if (!m_dimTimer) {
        m_dimTimer = new QTimer(this);
        m_dimTimer->setSingleShot(true);
        connect(m_dimTimer, &QTimer::timeout, this, &MainWindow::applyPendingVideoDimensions);
    }
    m_dimTimer->start(60);
}

void MainWindow::applyPendingVideoDimensions() {
    int vw = m_pendingVideoWidth;
    int vh = m_pendingVideoHeight;
    if (vw <= 0 || vh <= 0 || m_isFullscreen || isMaximized()) return;
    if (m_mpv && m_mpv->getCurrentFile().isEmpty()) return;

    if (m_defaultWindowSize == 0) {
        // 0: Do not resize (Keep current window size)
        return;
    }

    QScreen *sc = screen();
    if (!sc) sc = QGuiApplication::primaryScreen();
    QRect avail = sc ? sc->availableGeometry() : QRect(0, 0, 1920, 1080);

    const int titleH = 30;
    const int bottomH = 64;
    const int chromeH = titleH + bottomH;

    int maxVideoW = avail.width();
    int maxVideoH = avail.height() - chromeH;

    double multiplier = 1.0;
    if (m_defaultWindowSize == 2) {
        multiplier = 1.5;
    } else if (m_defaultWindowSize == 3) {
        multiplier = 2.0;
    } else if (m_defaultWindowSize == 4) {
        multiplier = std::min(static_cast<double>(maxVideoW) / vw, static_cast<double>(maxVideoH) / vh);
    }

    double scale = multiplier;
    if (vw * scale > maxVideoW || vh * scale > maxVideoH) {
        scale = std::min(static_cast<double>(maxVideoW) / vw, static_cast<double>(maxVideoH) / vh);
    }

    int targetVideoW = std::clamp(static_cast<int>(std::round(vw * scale)), 320, maxVideoW);
    int targetVideoH = std::clamp(static_cast<int>(std::round(vh * scale)), 180, maxVideoH);
    int targetW = targetVideoW;
    int targetH = targetVideoH + chromeH;

    int targetX = avail.x() + (avail.width() - targetW) / 2;
    int targetY = avail.y() + (avail.height() - targetH) / 2;

    setGeometry(targetX, targetY, targetW, targetH);
}

bool MainWindow::eventFilter(QObject *obj, QEvent *event) {
    if (event->type() == QEvent::MouseMove ||
        event->type() == QEvent::MouseButtonPress ||
        event->type() == QEvent::MouseButtonRelease ||
        event->type() == QEvent::Wheel) {
        onUserActivity();
    }

    if (!isMaximized() && !m_isFullscreen) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto *me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                int edge = calcResizeEdge(me->globalPosition().toPoint());
                if (edge != 0) {
                    m_resizing = true;
                    m_resizeEdge = edge;
                    m_dragStartPos = me->globalPosition().toPoint();
                    m_dragStartGeom = geometry();
                    grabMouse();
                    return true;
                }
            }
        } else if (event->type() == QEvent::MouseMove) {
            auto *me = static_cast<QMouseEvent*>(event);
            if (m_resizing) {
                performResize(me->globalPosition().toPoint());
                return true;
            } else if (!(me->buttons() & Qt::LeftButton)) {
                int edge = calcResizeEdge(me->globalPosition().toPoint());
                auto *src = qobject_cast<QWidget*>(obj);
                if (edge != 0) {
                    updateCursorForEdge(edge, src);
                    return true;
                } else if (m_cursorIsResize) {
                    updateCursorForEdge(0, src);
                }
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            auto *me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton && m_resizing) {
                m_resizing = false;
                m_resizeEdge = 0;
                releaseMouse();
                updateCursorForEdge(0, qobject_cast<QWidget*>(obj));
                return true;
            }
        } else if (event->type() == QEvent::Leave) {
            if (m_cursorIsResize && !m_resizing) {
                updateCursorForEdge(0, qobject_cast<QWidget*>(obj));
            }
        }
    }

    return QWidget::eventFilter(obj, event);
}

void MainWindow::updateLayout() {
    int w = width();
    int h = height();
    if (w <= 0 || h <= 0) return;

    const int titleH = 30;
    const int bottomH = 64;

    if (m_isFullscreen || m_isBorderlessFullscreen) {
        if (m_titleBar) {
            m_titleBar->setGeometry(0, 0, w, titleH);
        }
        if (m_videoWidget) {
            m_videoWidget->setGeometry(0, 0, w, h);
            m_videoWidget->lower();
        }
        if (m_idlePlaceholder) {
            m_idlePlaceholder->setGeometry(0, 0, w, h);
            if (m_idlePlaceholder->isVisible()) {
                m_idlePlaceholder->raise();
            }
        }
        if (m_bottomBar) {
            m_bottomBar->setGeometry(0, h - bottomH, w, bottomH);
        }
        handleFullscreenHover(QCursor::pos());
    } else {
        if (m_titleBar) {
            m_titleBar->show();
            m_titleBar->setGeometry(0, 0, w, titleH);
            m_titleBar->raise();
        }
        int videoY = titleH;
        int videoH = h - titleH - bottomH;
        if (videoH < 0) videoH = 0;
        if (m_videoWidget) {
            m_videoWidget->setGeometry(0, videoY, w, videoH);
            m_videoWidget->lower();
        }
        if (m_idlePlaceholder) {
            m_idlePlaceholder->setGeometry(0, videoY, w, videoH);
            if (m_idlePlaceholder->isVisible()) {
                m_idlePlaceholder->raise();
            }
        }
        if (m_bottomBar) {
            m_bottomBar->show();
            m_bottomBar->setGeometry(0, h - bottomH, w, bottomH);
            m_bottomBar->raise();
        }
    }
}

void MainWindow::setupUi() {
    // 1. TitleBar
    m_titleBar = new TitleBar(this);
    m_titleBar->setAttribute(Qt::WA_NativeWindow, true);
    m_titleBar->installEventFilter(this);
    connect(m_titleBar, &TitleBar::menuRequested, this, &MainWindow::showContextMenu);
    connect(m_titleBar, &TitleBar::middleClicked, this, &MainWindow::toggleFullscreen);
    connect(m_titleBar, &TitleBar::pinToggled, this, &MainWindow::setAlwaysOnTop);
    connect(m_titleBar, &TitleBar::minimizeRequested, this, &QWidget::showMinimized);
    connect(m_titleBar, &TitleBar::maximizeRequested, [this]() {
        if (isMaximized()) showNormal();
        else showMaximized();
    });
    connect(m_titleBar, &TitleBar::closeRequested, this, &QWidget::close);

    // 2. Video Viewport
    m_videoWidget = new VideoWidget(this);
    m_videoWidget->installEventFilter(this);

    // 2.5 Idle Placeholder Viewport
    m_idlePlaceholder = new IdlePlaceholder(this);
    m_idlePlaceholder->setAttribute(Qt::WA_NativeWindow, true);
    m_idlePlaceholder->installEventFilter(this);
    connect(m_idlePlaceholder, &IdlePlaceholder::doubleClicked, this, &MainWindow::toggleFullscreen);
    connect(m_idlePlaceholder, &IdlePlaceholder::contextMenuRequested, this, &MainWindow::showContextMenu);
    connect(m_idlePlaceholder, &IdlePlaceholder::filesDropped, this, [this](const QStringList &files) {
        if (!files.isEmpty()) {
            m_playlistF8->addFiles(files);
            playFile(files.first());
        }
    });

    connect(m_videoWidget, &VideoWidget::filesDropped, this, [this](const QStringList &files) {
        if (!files.isEmpty()) {
            m_playlistF8->addFiles(files);
            playFile(files.first());
        }
    });

    // 3. Bottom controls container (overlay in fullscreen, docked in windowed)
    m_bottomBar = new QWidget(this);
    m_bottomBar->setObjectName("BottomBar");
    m_bottomBar->setAttribute(Qt::WA_NativeWindow, true);
    m_bottomBar->setStyleSheet("QWidget#BottomBar { background-color: #1e1e1e; }");
    m_bottomBar->installEventFilter(this);

    auto *bottomLayout = new QVBoxLayout(m_bottomBar);
    bottomLayout->setContentsMargins(0, 0, 0, 0);
    bottomLayout->setSpacing(0);

    m_seekBar = new SeekBar(m_bottomBar);
    m_seekBar->installEventFilter(this);
    bottomLayout->addWidget(m_seekBar);

    m_controlBar = new ControlBar(m_bottomBar);
    m_controlBar->installEventFilter(this);
    bottomLayout->addWidget(m_controlBar);

    m_bottomBar->setFixedHeight(64);

    installRecursiveEventFilter(m_titleBar);
    installRecursiveEventFilter(m_videoWidget);
    installRecursiveEventFilter(m_idlePlaceholder);
    installRecursiveEventFilter(m_bottomBar);

    updateLayout();

    // Core MPV Engine
    m_mpv = new MpvController(m_videoWidget->getSurfaceWinId(), this);

    // Auxiliary Panels
    m_panelF7 = new ControlPanelF7(nullptr);
    m_panelF7->setAttribute(Qt::WA_QuitOnClose, false);
    m_playlistF8 = new PlaylistWindowF8(nullptr);
    m_playlistF8->setAttribute(Qt::WA_QuitOnClose, false);
    m_prefF5 = new PreferencesDialogF5(nullptr);
    m_prefF5->setAttribute(Qt::WA_QuitOnClose, false);
    m_contextMenu = new ContextMenu(this);

    // Connect MPV signals
    connect(m_mpv, &MpvController::timeChanged, this, &MainWindow::onTimeChanged);
    connect(m_mpv, &MpvController::durationChanged, this, &MainWindow::onDurationChanged);
    connect(m_mpv, &MpvController::playStateChanged, this, [this](bool playing) {
        bool hasMedia = m_mpv && !m_mpv->getCurrentFile().isEmpty();
        m_isPlaying = playing && hasMedia;
        m_controlBar->setPlayingState(m_isPlaying);
        if (m_isPlaying) {
            m_consecutiveLoadFailures = 0;
            if (m_idlePlaceholder) m_idlePlaceholder->hide();
        }
    });
    connect(m_mpv, &MpvController::volumeChanged, this, &MainWindow::onVolumeChanged);
    connect(m_mpv, &MpvController::muteChanged, this, &MainWindow::onMuteChanged);
    connect(m_mpv, &MpvController::speedChanged, this, &MainWindow::onSpeedChanged);
    connect(m_mpv, &MpvController::titleChanged, this, &MainWindow::onTitleChanged);
    connect(m_mpv, &MpvController::abRepeatUpdated, m_seekBar, &SeekBar::setAbRepeat);
    connect(m_mpv, &MpvController::playbackFinished, this, &MainWindow::onPlaybackFinished);
    connect(m_mpv, &MpvController::cacheChanged, m_seekBar, &SeekBar::setCacheRatio);
    connect(m_mpv, &MpvController::mediaPropertiesChanged, this, [this]() {
        m_controlBar->setHwDecState(m_mpv->isHardwareDecoding());
        m_controlBar->setVideoCodec(m_mpv->getVideoCodec());
        m_controlBar->setAudioCodec(m_mpv->getAudioCodec());
    });
    connect(m_mpv, &MpvController::videoDimensionsChanged, this, &MainWindow::onVideoDimensionsChanged);
    connect(m_mpv, &MpvController::loadFailed, this, &MainWindow::onLoadFailed);

    connect(m_mpv, &MpvController::chaptersChanged, [this]() {
        auto chaps = m_mpv->getChapters();
        QList<double> times;
        for (const auto &c : chaps) times.append(c.time);
        m_seekBar->setChapters(times);
    });

    connect(m_mpv, &MpvController::bookmarksChanged, [this]() {
        auto bms = m_mpv->getBookmarksForCurrentFile();
        QList<double> times;
        for (const auto &b : bms) times.append(b.time);
        m_seekBar->setBookmarks(times);
    });

    // Connect UI signals
    connect(m_seekBar, &SeekBar::seekRequested, [this](double s) { m_mpv->seek(s, false); });

    auto handlePlayOrOpen = [this]() {
        if (m_mpv->getCurrentFile().isEmpty()) {
            if (!m_lastFinishedFile.isEmpty()) {
                QString f = m_lastFinishedFile;
                QString t = m_lastFinishedTitle;
                playFile(f, t);
                return;
            }
            QString next = m_playlistF8->getNextFile();
            if (!next.isEmpty()) {
                playFile(next);
            } else {
                openFileDialog();
            }
        } else {
            if (m_mpv->isPlaybackFinished()) {
                if (m_idlePlaceholder) m_idlePlaceholder->hide();
                QString title = QFileInfo(m_mpv->getCurrentFile()).fileName();
                m_titleBar->setTitle(title.isEmpty() ? "Pet Player" : title);
            }
            m_mpv->togglePause();
        }
    };

    connect(m_controlBar, &ControlBar::playPauseClicked, handlePlayOrOpen);
    connect(m_controlBar, &ControlBar::stopClicked, [this]() {
        m_lastFinishedFile.clear();
        m_lastFinishedTitle.clear();
        m_mpv->stop();
        if (m_idlePlaceholder) {
            m_idlePlaceholder->show();
            m_idlePlaceholder->raise();
        }
        m_titleBar->setTitle("Pet Player");
        m_controlBar->setTime(0, 0);
        m_seekBar->setTime(0);
        m_seekBar->setDuration(0);
    });
    connect(m_controlBar, &ControlBar::prevClicked, this, &MainWindow::playPrev);
    connect(m_controlBar, &ControlBar::nextClicked, this, &MainWindow::playNext);
    connect(m_controlBar, &ControlBar::skipRequested, this, &MainWindow::seekDelta);
    connect(m_controlBar, &ControlBar::openClicked, this, &MainWindow::openFileDialog);
    connect(m_controlBar, &ControlBar::volumeChanged, m_mpv, &MpvController::setVolume);
    connect(m_controlBar, &ControlBar::muteToggled, m_mpv, &MpvController::toggleMute);
    connect(m_controlBar, &ControlBar::streamSelectorClicked, this, &MainWindow::showStreamSelectorMenu);
    connect(m_controlBar, &ControlBar::controlPanelToggled, this, &MainWindow::toggleControlPanel);
    connect(m_controlBar, &ControlBar::playlistToggled, this, &MainWindow::togglePlaylist);
    connect(m_controlBar, &ControlBar::fullscreenToggled, this, &MainWindow::toggleFullscreen);
    connect(m_controlBar, &ControlBar::hwDecClicked, m_mpv, &MpvController::toggleHwDec);
    connect(m_controlBar, &ControlBar::vr360Clicked, [this]() {
        m_mpv->toggle360Vr();
        m_controlBar->set360Active(m_mpv->is360Vr());
        m_videoWidget->setVrActive(m_mpv->is360Vr());
    });
    connect(m_controlBar, &ControlBar::stereo3dClicked, [this]() {
        m_mpv->toggle3d();
        update3dState();
    });
    connect(m_controlBar, &ControlBar::stereo3dMenuRequested, this, [this](const QPoint &pos) {
        QMenu menu(this);
        menu.setStyleSheet(PetPlayerTheme::STYLESHEET);
        m_contextMenu->populate3dMenu(&menu);
        menu.exec(m_controlBar->mapToGlobal(pos));
    });
    connect(m_controlBar, &ControlBar::subtitlesClicked, this, &MainWindow::openOnlineSubtitlesDialog);

    // Video surface events (Qt layer - single source of truth for mouse gestures)
    connect(m_videoWidget, &VideoWidget::singleClicked, this, &MainWindow::onVideoSingleClicked);
    connect(m_videoWidget, &VideoWidget::doubleClicked, this, &MainWindow::onVideoDoubleClicked);
    connect(m_videoWidget, &VideoWidget::middleClicked, this, &MainWindow::toggleFullscreen);
    connect(m_videoWidget, &VideoWidget::contextMenuRequested, this, &MainWindow::showContextMenu);
    connect(m_videoWidget, &VideoWidget::wheelVolumeChanged, this, &MainWindow::onVideoWheel);
    connect(m_videoWidget, &VideoWidget::vrDragDelta, this, [this](int dx, int dy) {
        if (m_mpv && m_mpv->is360Vr()) {
            m_mpv->adjustVrView(-dx * 0.2, dy * 0.2);
        }
    });
    connect(m_videoWidget, &VideoWidget::userActivityDetected, this, &MainWindow::onUserActivity);

    connect(m_playlistF8, &PlaylistWindowF8::itemSelected, this, [this](const QString &path, const QString &title) {
        playFile(path, title);
    });

    // F7 Control Panel Live Sync
    connect(m_mpv, &MpvController::speedChanged, m_panelF7, &ControlPanelF7::syncSpeed);
    connect(m_mpv, &MpvController::colorControlsChanged, m_panelF7, &ControlPanelF7::syncColorControls);
    connect(m_mpv, &MpvController::subFontSizeChanged, m_panelF7, &ControlPanelF7::syncSubFontSize);
    connect(m_mpv, &MpvController::subPosChanged, m_panelF7, &ControlPanelF7::syncSubPos);
    connect(m_mpv, &MpvController::subDelayChanged, m_panelF7, &ControlPanelF7::syncSubDelay);

    // F7 Control Panel
    connect(m_panelF7, &ControlPanelF7::colorChanged, m_mpv, &MpvController::setColorControls);
    connect(m_panelF7, &ControlPanelF7::videoResetRequested, m_mpv, &MpvController::resetColorControls);
    connect(m_panelF7, &ControlPanelF7::deinterlaceToggled, [this](bool d) { m_mpv->setDeinterlace(d ? "yes" : "no"); });
    connect(m_panelF7, &ControlPanelF7::flipHToggled, m_mpv, &MpvController::setFlipHorizontal);
    connect(m_panelF7, &ControlPanelF7::flipVToggled, m_mpv, &MpvController::setFlipVertical);
    connect(m_panelF7, &ControlPanelF7::debandToggled, m_mpv, &MpvController::setDeband);
    connect(m_panelF7, &ControlPanelF7::sharpenToggled, m_mpv, &MpvController::setSharpen);

    connect(m_panelF7, &ControlPanelF7::eqBandsChanged, m_mpv, &MpvController::setEqualizerBands);
    connect(m_panelF7, &ControlPanelF7::eqToggled, m_mpv, &MpvController::setEqualizerEnabled);
    connect(m_panelF7, &ControlPanelF7::normalizerToggled, m_mpv, &MpvController::setNormalizerEnabled);
    connect(m_panelF7, &ControlPanelF7::crossfeedToggled, m_mpv, &MpvController::setCrossfeedEnabled);

    connect(m_panelF7, &ControlPanelF7::subDelayChanged, m_mpv, &MpvController::setSubDelay);
    connect(m_panelF7, &ControlPanelF7::subFontSizeChanged, m_mpv, &MpvController::setSubFontSize);
    connect(m_panelF7, &ControlPanelF7::subPosChanged, m_mpv, &MpvController::setSubPos);
    connect(m_panelF7, &ControlPanelF7::subAlignChanged, m_mpv, &MpvController::setSubtitleAlignment);

    connect(m_panelF7, &ControlPanelF7::speedChanged, m_mpv, &MpvController::setSpeed);
    connect(m_panelF7, &ControlPanelF7::abAClicked, m_mpv, &MpvController::setAbA);
    connect(m_panelF7, &ControlPanelF7::abBClicked, m_mpv, &MpvController::setAbB);
    connect(m_panelF7, &ControlPanelF7::abClearClicked, this, [this]() { m_mpv->clearAbRepeat(); });
    connect(m_panelF7, &ControlPanelF7::skipIntroChanged, m_mpv, &MpvController::setSkipIntroSeconds);
    connect(m_panelF7, &ControlPanelF7::skipOutroChanged, m_mpv, &MpvController::setSkipOutroSeconds);

    // F5 Preferences
    connect(m_prefF5, &PreferencesDialogF5::settingsApplied, this, &MainWindow::applyPreferences);
}

void MainWindow::applyPreferences() {
    QSettings s("PetPlayerLinux", "PetPlayer");

    QString hwdec = s.value("video/hwdec", "auto-safe").toString();
    m_mpv->setHwDec(hwdec);

    QString scale = s.value("video/scaler", "spline36").toString();
    m_mpv->setScalingAlgorithm(scale);

    QString hdr = s.value("video/hdr", "auto").toString();
    m_mpv->setHdrToneMapping(hdr);

    QString deint = s.value("video/deinterlace", "no").toString();
    m_mpv->setDeinterlace(deint);

    m_mpv->setDeband(s.value("video/deband", false).toBool());
    m_mpv->setSharpen(s.value("video/sharpen", false).toBool());

    QString audioDev = s.value("audio/device", "auto").toString();
    m_mpv->setAudioDevice(audioDev);

    m_mpv->setNormalizerEnabled(s.value("audio/normalizer", false).toBool());
    m_mpv->setCrossfeedEnabled(s.value("audio/crossfeed", false).toBool());
    m_mpv->setAudioSpdif(s.value("audio/spdif", false).toBool());

    QString font = s.value("subtitles/fontFamily", "Sans Serif").toString();
    m_mpv->setSubtitleFont(font);

    int fontSize = s.value("subtitles/fontSize", 45).toInt();
    m_mpv->setSubFontSize(fontSize);

    QString subColor = s.value("subtitles/colorHex", "#FFFF00").toString();
    if (!subColor.isEmpty()) {
        m_mpv->setSubtitleColor(subColor);
    }

    int subPos = s.value("subtitles/verticalMargin", 100).toInt();
    m_mpv->setSubPos(subPos);

    QString audioPrio = s.value("audio/priority", "eng,kor,jpn,chi,spa").toString();
    m_mpv->setAudioPriority(audioPrio);

    QString subPrio = s.value("subtitles/priority", "eng,kor,jpn,chi,spa").toString();
    m_mpv->setSubtitlePriority(subPrio);

    m_mpv->setSkipIntroSeconds(s.value("playback/skipIntro", 0).toInt());
    m_mpv->setSkipOutroSeconds(s.value("playback/skipOutro", 0).toInt());
    m_mpv->setSeamlessPlayback(s.value("playback/seamless", false).toBool());

    int finishIdx = s.value("playback/finishActionIndex", 0).toInt();
    MpvController::FinishAction fa = MpvController::FinishAction::PlayNext;
    if (finishIdx == 1) fa = MpvController::FinishAction::RepeatFile;
    else if (finishIdx == 2) fa = MpvController::FinishAction::RepeatPlaylist;
    else if (finishIdx == 3) fa = MpvController::FinishAction::Stop;
    else if (finishIdx == 4) fa = MpvController::FinishAction::Quit;
    m_mpv->setFinishAction(fa);

    m_seekStep = s.value("playback/seekStep", 5.0).toDouble();
    m_pauseOnMinimize = s.value("general/pauseOnMinimize", false).toBool();
    m_addFolderFiles = s.value("general/addFolderFiles", false).toBool();
    m_autoPlayNextFolderVideo = s.value("playback/autoPlayNextFolderVideo", true).toBool();
    m_folderSortMode = s.value("playback/folderSortMode", 0).toInt();
    m_folderLoop = s.value("playback/folderLoop", false).toBool();
    m_defaultWindowSize = s.value("playback/defaultWindowSize", 0).toInt();
    m_mpv->setResumeEnabled(s.value("general/resume", true).toBool());

    int maxVol = s.value("audio/maxVolume", 200).toInt();
    m_mpv->setMaxVolume(maxVol);
    m_controlBar->setMaxVolume(maxVol);

    m_mouseLeftClick = s.value("mouse/leftClick", 0).toInt();
    m_mouseLeftDblClick = s.value("mouse/leftDblClick", 0).toInt();
    m_mouseWheel = s.value("mouse/wheel", 0).toInt();

    setAlwaysOnTop(s.value("general/alwaysOnTop", false).toBool());

    if (m_panelF7) m_panelF7->reloadSettings();
}

void MainWindow::setAlwaysOnTop(bool enable) {
    m_isAlwaysOnTop = enable;
    QSettings("PetPlayerLinux", "PetPlayer").setValue("general/alwaysOnTop", enable);
    if (m_titleBar) {
        m_titleBar->setPinned(enable);
    }

    // Set _NET_WM_STATE_ABOVE via X11 client message on X11/xcb without recreating the window or breaking mpv/OpenGL context
    bool x11Success = false;
    if (QGuiApplication::platformName() == "xcb") {
        Display *display = XOpenDisplay(nullptr);
        if (display) {
            Window xid = static_cast<Window>(winId());
            Atom netWmState = XInternAtom(display, "_NET_WM_STATE", False);
            Atom netWmStateAbove = XInternAtom(display, "_NET_WM_STATE_ABOVE", False);

            XEvent xev;
            memset(&xev, 0, sizeof(xev));
            xev.type = ClientMessage;
            xev.xclient.window = xid;
            xev.xclient.message_type = netWmState;
            xev.xclient.format = 32;
            xev.xclient.data.l[0] = enable ? 1 : 0; // 1 = _NET_WM_STATE_ADD, 0 = _NET_WM_STATE_REMOVE
            xev.xclient.data.l[1] = netWmStateAbove;
            xev.xclient.data.l[2] = 0;
            xev.xclient.data.l[3] = 1; // source indication: normal application
            xev.xclient.data.l[4] = 0;

            Window root = DefaultRootWindow(display);
            XSendEvent(display, root, False,
                       SubstructureRedirectMask | SubstructureNotifyMask, &xev);
            XFlush(display);
            XCloseDisplay(display);
            x11Success = true;
        }
    }

    if (!x11Success) {
        setWindowFlag(Qt::WindowStaysOnTopHint, enable);
        show();
        if (m_mpv && m_videoWidget) {
            m_mpv->setWindowId(m_videoWidget->getSurfaceWinId());
        }
    }

    if (m_mpv) {
        m_mpv->showOsdMessage(enable ? "Always On Top: ON" : "Always On Top: OFF");
    }
}

void MainWindow::setupShortcuts() {
    auto bind = [this](const QKeySequence &ks, auto slot) {
        auto *sc = new QShortcut(ks, this);
        sc->setContext(Qt::WindowShortcut);
        connect(sc, &QShortcut::activated, this, slot);
    };

    // --- QUICK START & GENERAL ---
    bind(QKeySequence(Qt::Key_Space), [this]() {
        if (m_mpv->getCurrentFile().isEmpty()) {
            if (!m_lastFinishedFile.isEmpty()) {
                QString f = m_lastFinishedFile;
                QString t = m_lastFinishedTitle;
                playFile(f, t);
                return;
            }
            QString next = m_playlistF8->getNextFile();
            if (!next.isEmpty()) {
                playFile(next);
            } else {
                openFileDialog();
            }
        } else {
            if (m_mpv->isPlaybackFinished()) {
                if (m_idlePlaceholder) m_idlePlaceholder->hide();
                QString title = QFileInfo(m_mpv->getCurrentFile()).fileName();
                m_titleBar->setTitle(title.isEmpty() ? "Pet Player" : title);
            }
            m_mpv->togglePause();
        }
    });
    bind(QKeySequence("Ctrl+Space"), [this]() {
        m_lastFinishedFile.clear();
        m_lastFinishedTitle.clear();
        m_mpv->stop();
        if (m_idlePlaceholder) {
            m_idlePlaceholder->show();
            m_idlePlaceholder->raise();
        }
        m_titleBar->setTitle("Pet Player");
        m_controlBar->setTime(0, 0);
        m_seekBar->setTime(0);
        m_seekBar->setDuration(0);
    });
    bind(QKeySequence(Qt::Key_Return), [this]() { toggleFullscreen(); });
    bind(QKeySequence(Qt::Key_Enter), [this]() { toggleFullscreen(); });
    bind(QKeySequence("Alt+Return"), [this]() { toggleFullscreenKeepAspect(); });
    bind(QKeySequence("Alt+Enter"), [this]() { toggleFullscreenKeepAspect(); });
    bind(QKeySequence("Ctrl+Return"), [this]() { toggleFullscreenStretch(); });
    bind(QKeySequence("Ctrl+Enter"), [this]() { toggleFullscreenStretch(); });
    bind(QKeySequence("Ctrl+Alt+Return"), [this]() { toggleFullscreenCustom(); });
    bind(QKeySequence("Ctrl+Alt+Enter"), [this]() { toggleFullscreenCustom(); });
    bind(QKeySequence("Ctrl+Shift+Return"), [this]() { toggleFullscreenNextScreen(); });
    bind(QKeySequence("Ctrl+Shift+Enter"), [this]() { toggleFullscreenNextScreen(); });
    bind(QKeySequence(Qt::Key_Escape), [this]() { if (m_isFullscreen) exitFullscreen(); });
    bind(QKeySequence(Qt::Key_Tab), [this]() { m_mpv->toggleTabInfo(); });

    bind(QKeySequence(Qt::Key_F1), [this]() {
        QMessageBox::about(this, "About Pet Player Linux",
            "<h3>Pet Player for Linux (mpv backend)</h3>"
            "<p>A feature-complete, modern media player engineered for Linux.</p>"
            "<p>Supports default playback shortcuts, UI themes, and hardware acceleration.</p>");
    });
    bind(QKeySequence(Qt::Key_F5), [this]() { openPreferences(); });
    bind(QKeySequence(Qt::Key_F6), [this]() { togglePlaylist(); });
    bind(QKeySequence(Qt::Key_F7), [this]() { toggleControlPanel(); });
    bind(QKeySequence(Qt::Key_F8), [this]() { togglePlaylist(); });
    bind(QKeySequence("Ctrl+F1"), [this]() { openCodecInfoDialog(); });
    bind(QKeySequence("Alt+F4"), [this]() { close(); });

    // --- OPEN ---
    bind(QKeySequence(Qt::Key_F3), [this]() { openFileDialog(); });
    bind(QKeySequence("Ctrl+O"), [this]() { openFileDialog(); });
    bind(QKeySequence(Qt::Key_F2), [this]() { openFolderDialog(); });
    bind(QKeySequence(Qt::Key_F12), [this]() { openFileDialog(); });
    bind(QKeySequence("Ctrl+F12"), [this]() { m_contextMenu->exec(mapToGlobal(QPoint(width()/2, height()/2))); });
    bind(QKeySequence("Ctrl+U"), [this]() { openUrlDialog(); });
    bind(QKeySequence("Alt+F12"), [this]() { openUrlDialog(); });
    bind(QKeySequence("Ctrl+V"), [this]() { openFromClipboard(); });
    bind(QKeySequence("Ctrl+S"), [this]() { m_mpv->openScreenCapture(); });
    bind(QKeySequence("Ctrl+J"), [this]() { m_mpv->openWebcam(); });
    bind(QKeySequence("Ctrl+W"), [this]() { m_mpv->loadFile("av://v4l2:/dev/video0"); });
    bind(QKeySequence("Ctrl+K"), [this]() { openCaptureDeviceDialog(); });
    bind(QKeySequence("Alt+D"), [this]() { openCaptureDeviceDialog(); });
    bind(QKeySequence("Ctrl+D"), [this]() { m_mpv->openOpticalDisc("/dev/cdrom"); });
    bind(QKeySequence("Ctrl+Alt+D"), [this]() { m_mpv->loadFile("bdnav://"); });
    bind(QKeySequence("Alt+O"), [this]() {
        QString file = QFileDialog::getOpenFileName(this, "Load Subtitle", "", "Subtitles (*.srt *.ass *.ssa *.vtt *.smi *.sub);;All Files (*.*)");
        if (!file.isEmpty()) m_mpv->loadExternalSub(file);
    });
    bind(QKeySequence("Ctrl+Alt+Y"), [this]() { m_mpv->reloadSubtitle(); });
    bind(QKeySequence("Ctrl+Y"), [this]() {
        QString cur = m_mpv->getCurrentFile();
        if (!cur.isEmpty()) playFile(cur);
    });

    // --- PLAYBACK: GENERAL ---
    bind(QKeySequence(Qt::Key_PageUp), [this]() { playPrev(); });
    bind(QKeySequence(Qt::Key_PageDown), [this]() { playNext(); });
    bind(QKeySequence("H"), [this]() { openBookmarkDialog(); });
    bind(QKeySequence("Ctrl+B"), [this]() { openBookmarkDialog(); });
    bind(QKeySequence("P"), [this]() { m_mpv->addBookmark(); });
    bind(QKeySequence("Shift+PageUp"), [this]() { m_mpv->prevChapter(); });
    bind(QKeySequence("Shift+PageDown"), [this]() { m_mpv->nextChapter(); });

    // --- PLAYBACK: JUMP ---
    bind(QKeySequence("D"), [this]() { m_mpv->frameBackStep(); });
    bind(QKeySequence("F"), [this]() { m_mpv->frameStep(); });
    bind(QKeySequence("Shift+Ctrl+Left"), [this]() { m_mpv->seekKeyframe(-1); });
    bind(QKeySequence("Shift+Ctrl+Right"), [this]() { m_mpv->seekKeyframe(1); });
    bind(QKeySequence(Qt::Key_Left), [this]() { seekDelta(-m_seekStep); });
    bind(QKeySequence(Qt::Key_Right), [this]() { seekDelta(m_seekStep); });
    bind(QKeySequence("Ctrl+Left"), [this]() { seekDelta(-30.0); });
    bind(QKeySequence("Ctrl+Right"), [this]() { seekDelta(30.0); });
    bind(QKeySequence("Shift+Left"), [this]() { seekDelta(-60.0); });
    bind(QKeySequence("Shift+Right"), [this]() { seekDelta(60.0); });
    bind(QKeySequence("Ctrl+Alt+Left"), [this]() { seekDelta(-300.0); });
    bind(QKeySequence("Ctrl+Alt+Right"), [this]() { seekDelta(300.0); });
    bind(QKeySequence(Qt::Key_Backspace), [this]() { m_mpv->seek(0.0, false); m_mpv->showOsdMessage("Jump to Beginning"); });
    bind(QKeySequence("Ctrl+Backspace"), [this]() { m_mpv->seek(m_mpv->getDuration() / 2.0, false); m_mpv->showOsdMessage("Jump to Middle"); });
    bind(QKeySequence("Shift+Backspace"), [this]() { m_mpv->seek(std::max(0.0, m_mpv->getDuration() - 30.0), false); m_mpv->showOsdMessage("Jump to -30s Before End"); });
    bind(QKeySequence(Qt::Key_Home), [this]() { m_mpv->stepSubtitle(-1); });
    bind(QKeySequence(Qt::Key_End), [this]() { m_mpv->stepSubtitle(1); });
    bind(QKeySequence("Ctrl+Home"), [this]() { m_mpv->stepSubtitle(0); });
    bind(QKeySequence("G"), [this]() { openGotoTimeDialog(); });
    bind(QKeySequence("Shift+Z"), [this]() { openThumbnailSheetDialog(); });
    bind(QKeySequence("Alt+Z"), [this]() { openBookmarkDialog(); });

    // --- PLAYBACK: SPEED ---
    bind(QKeySequence("Z"), [this]() { speedDown(); });
    bind(QKeySequence("X"), [this]() { setSpeed(1.0); });
    bind(QKeySequence("C"), [this]() { speedUp(); });

    // --- PLAYLIST ---
    bind(QKeySequence("Shift+Del"), [this]() { m_playlistF8->removeSelected(); });
    bind(QKeySequence("Ctrl+Shift+Del"), [this]() { m_playlistF8->removeSelected(); });

    // --- A-B REPEAT ---
    bind(QKeySequence("["), [this]() { m_mpv->setAbA(); });
    bind(QKeySequence("Shift+["), [this]() { m_mpv->resetAbA(); });
    bind(QKeySequence("Ctrl+["), [this]() { m_mpv->shiftAbA(-0.1); });
    bind(QKeySequence("Alt+["), [this]() { m_mpv->shiftAbA(0.1); });
    bind(QKeySequence("]"), [this]() { m_mpv->setAbB(); });
    bind(QKeySequence("Shift+]"), [this]() { m_mpv->resetAbB(); });
    bind(QKeySequence("Ctrl+]"), [this]() { m_mpv->shiftAbB(-0.1); });
    bind(QKeySequence("Alt+]"), [this]() { m_mpv->shiftAbB(0.1); });
    bind(QKeySequence("Ctrl+Alt+["), [this]() { m_mpv->shiftBothAb(-0.1); });
    bind(QKeySequence("Ctrl+Alt+]"), [this]() { m_mpv->shiftBothAb(0.1); });
    bind(QKeySequence("Ctrl+\\"), [this]() { m_mpv->autoRepeatSubtitleSection(); });
    bind(QKeySequence(Qt::Key_Insert), [this]() { m_mpv->autoRepeatSubtitleSection(); });
    bind(QKeySequence("Alt+\\"), [this]() { m_mpv->autoRepeatMarkerSection(); });
    bind(QKeySequence("\\"), [this]() { m_mpv->toggleAbRepeat(); });
    bind(QKeySequence("Shift+\\"), [this]() { openPreferences(); });

    // --- SUBTITLES ---
    bind(QKeySequence("L"), [this]() { m_mpv->cycleSubtitleTrack(); });
    bind(QKeySequence("Alt+L"), [this]() { m_mpv->cycleSubtitleTrack(); });
    bind(QKeySequence("Alt+H"), [this]() { m_mpv->toggleSubVisibility(); });
    bind(QKeySequence("Alt+E"), [this]() { openSubtitleExplorerDialog(); });
    bind(QKeySequence("Ctrl+Alt+O"), [this]() { openOnlineSubtitlesDialog(); });
    bind(QKeySequence("Alt+P"), [this]() { openWhisperDialog(); });
    bind(QKeySequence("Alt+I"), [this]() { m_mpv->toggleSubVisibility(); });
    bind(QKeySequence("Alt+B"), [this]() { m_mpv->toggleSubBold(); });
    bind(QKeySequence("Alt+PageUp"), [this]() { m_mpv->adjustSubFontSize(2); });
    bind(QKeySequence("Alt+PageDown"), [this]() { m_mpv->adjustSubFontSize(-2); });
    bind(QKeySequence("Alt+F"), [this]() { openPreferences(); });
    bind(QKeySequence("Alt+Home"), [this]() { m_mpv->setSubPos(100); });
    bind(QKeySequence("Alt+Up"), [this]() { m_mpv->adjustSubPos(-2); });
    bind(QKeySequence("Alt+Down"), [this]() { m_mpv->adjustSubPos(2); });
    bind(QKeySequence("Alt+Left"), [this]() { seekDelta(-60.0); });
    bind(QKeySequence("Alt+Right"), [this]() { seekDelta(60.0); });
    bind(QKeySequence(">"), [this]() { adjustSubDelay(0.1); });
    bind(QKeySequence("."), [this]() { adjustSubDelay(0.1); });
    bind(QKeySequence("<"), [this]() { adjustSubDelay(-0.1); });
    bind(QKeySequence(","), [this]() { adjustSubDelay(-0.1); });
    bind(QKeySequence("Ctrl+>"), [this]() { adjustSubDelay(0.5); });
    bind(QKeySequence("Ctrl+."), [this]() { adjustSubDelay(0.5); });
    bind(QKeySequence("Ctrl+<"), [this]() { adjustSubDelay(-0.5); });
    bind(QKeySequence("Ctrl+,"), [this]() { adjustSubDelay(-0.5); });
    bind(QKeySequence("Alt+>"), [this]() { adjustSubDelay(0.05); });
    bind(QKeySequence("Alt+."), [this]() { adjustSubDelay(0.05); });
    bind(QKeySequence("Alt+<"), [this]() { adjustSubDelay(-0.05); });
    bind(QKeySequence("Alt+,"), [this]() { adjustSubDelay(-0.05); });
    bind(QKeySequence("/"), [this]() { m_mpv->setSubDelay(0.0); });
    bind(QKeySequence("Alt+S"), [this]() { m_mpv->saveSubtitleCopy(); });
    bind(QKeySequence("Ctrl+Shift+S"), [this]() { m_mpv->saveSubtitleCopy(); });
    bind(QKeySequence("Ctrl+Alt+S"), [this]() { m_mpv->saveSubtitleCopy(); });

    // --- VIDEO ---
    bind(QKeySequence("V"), [this]() { showStreamSelectorMenu(); });
    bind(QKeySequence("Alt+V"), [this]() { m_mpv->cycleVideoTrack(); });
    bind(QKeySequence("S"), [this]() { m_mpv->toggleDeband(); });
    bind(QKeySequence("Shift+P"), [this]() { m_mpv->toggleSharpen(); });
    bind(QKeySequence("Ctrl+Alt+P"), [this]() { m_mpv->toggleSharpen(); });
    bind(QKeySequence("J"), [this]() { m_mpv->toggle3d(); update3dState(); });
    bind(QKeySequence("Ctrl+Alt+3"), [this]() { m_mpv->toggle3d(); update3dState(); });
    bind(QKeySequence("Ctrl+Alt+J"), [this]() { m_mpv->cycle3dMode(); update3dState(); });
    bind(QKeySequence("Ctrl+X"), [this]() { m_mpv->toggleVideoTransform(); });
    bind(QKeySequence("Ctrl+I"), [this]() { m_mpv->cycleDeinterlace(); });
    bind(QKeySequence("Ctrl+Q"), [this]() { m_mpv->cycleAspectRatio(); });
    bind(QKeySequence("Ctrl+P"), [this]() { m_mpv->toggleFlipVertical(); });
    bind(QKeySequence("Ctrl+Z"), [this]() { m_mpv->toggleFlipHorizontal(); });
    bind(QKeySequence("Ctrl+R"), [this]() { m_mpv->toggleSharpen(); });
    bind(QKeySequence("Ctrl+L"), [this]() { m_mpv->toggleLevelControl(); });
    bind(QKeySequence("Ctrl+H"), [this]() { m_mpv->toggleDeband(); });
    bind(QKeySequence("Ctrl+N"), [this]() { m_mpv->toggleDenoise(); });
    bind(QKeySequence("Ctrl+M"), [this]() { m_mpv->toggleDenoise(); });

    // Color controls
    bind(QKeySequence("Q"), [this]() { m_mpv->toggleColorControls(); });
    bind(QKeySequence("W"), [this]() { m_mpv->adjustBrightness(-1); });
    bind(QKeySequence("E"), [this]() { m_mpv->adjustBrightness(1); });
    bind(QKeySequence("R"), [this]() { m_mpv->adjustContrast(-1); });
    bind(QKeySequence("T"), [this]() { m_mpv->adjustContrast(1); });
    bind(QKeySequence("Y"), [this]() { m_mpv->adjustSaturation(-1); });
    bind(QKeySequence("U"), [this]() { m_mpv->adjustSaturation(1); });
    bind(QKeySequence("I"), [this]() { m_mpv->adjustHue(-1); });
    bind(QKeySequence("O"), [this]() { m_mpv->adjustHue(1); });

    // Rotation & Capture
    bind(QKeySequence("Alt+K"), [this]() { m_mpv->cycleRotation(); });
    bind(QKeySequence("K"), [this]() { takeScreenshot(); });
    bind(QKeySequence("Alt+N"), [this]() { openThumbnailSheetDialog(); });
    bind(QKeySequence("Ctrl+G"), [this]() { openVideoRecordDialog(); });
    bind(QKeySequence("Ctrl+Alt+G"), [this]() { m_mpv->burstCapture(10, 200); });
    bind(QKeySequence("Ctrl+Shift+C"), [this]() { copyCurrentFrameToClipboard(); });
    bind(QKeySequence("Ctrl+Shift+T"), [this]() { copyCurrentTimeToClipboard(); });
    bind(QKeySequence("Ctrl+E"), [this]() { takeScreenshot(); });
    bind(QKeySequence("Ctrl+Alt+E"), [this]() { takeScreenshot(); });
    bind(QKeySequence("Ctrl+A"), [this]() { openVideoRecordDialog(); });
    bind(QKeySequence("Ctrl+Shift+A"), [this]() {
        if (m_mpv->isRecording()) m_mpv->stopRecording();
        else openVideoRecordDialog();
    });
    bind(QKeySequence("Alt+C"), [this]() { openVideoRecordDialog(); });

    // --- AUDIO ---
    bind(QKeySequence(Qt::Key_Up), [this]() { adjustVolume(2); });
    bind(QKeySequence(Qt::Key_Down), [this]() { adjustVolume(-2); });
    bind(QKeySequence("Shift+Up"), [this]() { adjustVolume(5); });
    bind(QKeySequence("Shift+Down"), [this]() { adjustVolume(-5); });
    bind(QKeySequence("M"), [this]() { m_mpv->toggleMute(); });
    bind(QKeySequence("A"), [this]() { m_mpv->cycleAudioTrack(); });
    bind(QKeySequence("Alt+A"), [this]() { m_mpv->cycleAudioTrack(); });
    bind(QKeySequence("Shift+E"), [this]() { m_mpv->toggleEqualizer(); });
    bind(QKeySequence("Shift+X"), [this]() { m_mpv->toggleAudioTransform(); });
    bind(QKeySequence("Shift+>"), [this]() { adjustAudioDelay(0.1); });
    bind(QKeySequence("Shift+."), [this]() { adjustAudioDelay(0.1); });
    bind(QKeySequence("Shift+<"), [this]() { adjustAudioDelay(-0.1); });
    bind(QKeySequence("Shift+,"), [this]() { adjustAudioDelay(-0.1); });
    bind(QKeySequence("Shift+N"), [this]() { m_mpv->toggleNormalizer(); });
    bind(QKeySequence("Shift+C"), [this]() { m_mpv->toggleCrystality(); });
    bind(QKeySequence("Shift+D"), [this]() { m_mpv->toggleNoiseReduction(); });
    bind(QKeySequence("Shift+R"), [this]() { m_mpv->toggleReverb(); });
    bind(QKeySequence("Shift+V"), [this]() { m_mpv->toggleVoiceRemoval(); });
    bind(QKeySequence("Shift+A"), [this]() { m_mpv->toggleVoiceEmphasis(); });
    bind(QKeySequence("Shift+T"), [this]() { m_mpv->toggleSwapStereo(); });
    bind(QKeySequence("Shift+G"), [this]() { openVideoRecordDialog(); });
    bind(QKeySequence("Shift+H"), [this]() { m_mpv->adjustPitch(-0.05); });
    bind(QKeySequence("Shift+J"), [this]() { m_mpv->adjustPitch(0.05); });
    bind(QKeySequence("Shift+K"), [this]() { m_mpv->resetPitch(); });

    // --- MISC & FAVORITES ---
    bind(QKeySequence("Alt+Insert"), [this]() { m_mpv->showOsdMessage("Added to Favorites"); });
    bind(QKeySequence("Ctrl+Insert"), [this]() { m_mpv->showOsdMessage("Folder Added to Favorites"); });
    bind(QKeySequence(Qt::Key_F4), [this]() {
        m_lastFinishedFile.clear();
        m_lastFinishedTitle.clear();
        m_mpv->stop();
        if (m_idlePlaceholder) {
            m_idlePlaceholder->show();
            m_idlePlaceholder->raise();
        }
        m_titleBar->setTitle("Pet Player");
        m_controlBar->setTime(0, 0);
        m_seekBar->setTime(0);
        m_seekBar->setDuration(0);
    });
    bind(QKeySequence("Ctrl+F"), [this]() { openFolderDialog(); });
    bind(QKeySequence("Shift+L"), [this]() { m_mpv->showOsdMessage("Interface Language: English (Translations coming soon)"); });
    bind(QKeySequence("Ctrl+T"), [this]() {
        setAlwaysOnTop(!m_isAlwaysOnTop);
    });
    bind(QKeySequence("Ctrl+Alt+A"), [this]() { m_mpv->cycleFinishAction(); });

    // --- FRAME SIZE (NUMPAD / PAN & ZOOM) ---
    bind(QKeySequence("Ctrl+Alt+0"), [this]() { m_mpv->cycleFrameSizePreset(); });
    bind(QKeySequence("Ctrl+Alt+5"), [this]() { m_mpv->resetPanZoom(); });
    bind(QKeySequence("Ctrl+Alt+9"), [this]() { m_mpv->adjustZoom(0.05); });
    bind(QKeySequence("Ctrl+Alt+1"), [this]() { m_mpv->adjustZoom(-0.05); });
    bind(QKeySequence("Ctrl+Alt+6"), [this]() { m_mpv->adjustScale(0.05, 0.0); });
    bind(QKeySequence("Ctrl+Alt+4"), [this]() { m_mpv->adjustScale(-0.05, 0.0); });
    bind(QKeySequence("Ctrl+Alt+8"), [this]() { m_mpv->adjustScale(0.0, 0.05); });
    bind(QKeySequence("Ctrl+Alt+2"), [this]() { m_mpv->adjustScale(0.0, -0.05); });

    // --- ASPECT RATIO ---
    bind(QKeySequence("Ctrl+F5"), [this]() { m_mpv->cycleAspectRatio(); });
    bind(QKeySequence("Ctrl+F6"), [this]() { m_mpv->cycleAspectRatio(); });

    // --- WINDOW SIZE & PRESETS ---
    bind(QKeySequence("1"), [this]() { setWindowPreset(0.5); });
    bind(QKeySequence("2"), [this]() { setWindowPreset(1.0); });
    bind(QKeySequence("3"), [this]() { setWindowPreset(1.5); });
    bind(QKeySequence("4"), [this]() { setWindowPreset(2.0); });
    bind(QKeySequence("5"), [this]() { setWindowPreset(0.0); });
    bind(QKeySequence("6"), [this]() { setWindowPreset(-1.0); });
    bind(QKeySequence("7"), [this]() { setWindowPreset(-4.0); });
    bind(QKeySequence("8"), [this]() { setWindowPreset(-2.0); });
    bind(QKeySequence("9"), [this]() { setWindowPreset(-3.0); });
    bind(QKeySequence("0"), [this]() { moveWindowPreset(0); });
    bind(QKeySequence("Alt+1"), [this]() { setWindowPreset(0.30); });
    bind(QKeySequence("Alt+2"), [this]() { setWindowPreset(0.45); });
    bind(QKeySequence("Alt+3"), [this]() { setWindowPreset(0.60); });
    bind(QKeySequence("Alt+4"), [this]() { setWindowPreset(0.75); });
    bind(QKeySequence("Ctrl+Alt++"), [this]() { adjustWindowScale(1.1); });
    bind(QKeySequence("Ctrl+Alt+="), [this]() { adjustWindowScale(1.1); });
    bind(QKeySequence("Ctrl+Alt+-"), [this]() { adjustWindowScale(0.9); });

    // Moving window
    bind(QKeySequence("Alt+Shift+Left"), [this]() { moveWindowPreset(5); });
    bind(QKeySequence("Alt+Shift+Right"), [this]() { moveWindowPreset(6); });
    bind(QKeySequence("Alt+Shift+Up"), [this]() { moveWindowPreset(7); });
    bind(QKeySequence("Alt+Shift+Down"), [this]() { moveWindowPreset(8); });
    bind(QKeySequence("Alt+Shift+C"), [this]() { moveWindowPreset(0); });
}

void MainWindow::playFile(const QString &pathOrUrl, const QString &title) {
    if (pathOrUrl.isEmpty()) return;
    if (m_idlePlaceholder) m_idlePlaceholder->hide();

    // Check if path or URL is an M3U playlist and no specific item was selected
    if (title.isEmpty() && isM3uPathOrUrl(pathOrUrl)) {
        loadAndPlayM3u(pathOrUrl);
        return;
    }

    m_currentMediaTitle = title;
    m_lastFinishedFile.clear();
    m_lastFinishedTitle.clear();
    m_consecutiveLoadFailures = 0;

    if (m_addFolderFiles && QFile::exists(pathOrUrl)) {
        QFileInfo fi(pathOrUrl);
        QDir dir = fi.dir();
        QStringList nameFilters;
        nameFilters << "*.mp4" << "*.mkv" << "*.avi" << "*.mov" << "*.webm" << "*.flv"
                    << "*.wmv" << "*.m4v" << "*.ts" << "*.mp3" << "*.flac" << "*.wav"
                    << "*.ogg" << "*.m4a" << "*.aac" << "*.opus" << "*.m3u" << "*.m3u8";
        QStringList siblingFiles = dir.entryList(nameFilters, QDir::Files, QDir::Name);
        if (siblingFiles.size() > 1) {
            QStringList fullPaths;
            for (const QString &f : siblingFiles) {
                fullPaths.append(dir.absoluteFilePath(f));
            }
            m_playlistF8->addFiles(fullPaths);
        }
    }

    m_mpv->loadFile(pathOrUrl);
    m_isPlaying = true;
    m_controlBar->setPlayingState(true);
    m_playlistF8->setCurrentFile(pathOrUrl);

    // Update window title, title bar, and show channel OSD immediately
    if (!title.isEmpty()) {
        m_titleBar->setTitle(title);
        setWindowTitle(QString("Pet Player - %1").arg(title));
        int curIdx = m_playlistF8->getCurrentIndex();
        int total = m_playlistF8->getTotalCount();
        auto curItem = m_playlistF8->getCurrentPlaylistItem();
        QString grp = curItem.group.isEmpty() ? "" : QString(" (%1)").arg(curItem.group);
        if (total > 0 && curIdx >= 0) {
            m_mpv->showOsdMessage(QString("[%1/%2] %3%4").arg(curIdx + 1).arg(total).arg(title, grp), 3000);
        } else {
            m_mpv->showOsdMessage(title, 2500);
        }
    } else {
        QFileInfo fi(pathOrUrl);
        QString display = fi.fileName().isEmpty() ? pathOrUrl : fi.fileName();
        m_titleBar->setTitle(display);
        setWindowTitle(QString("Pet Player - %1").arg(display));
    }

    auto bms = m_mpv->getBookmarksForFile(pathOrUrl);
    QList<double> times;
    for (const auto &b : bms) times.append(b.time);
    m_seekBar->setBookmarks(times);
}

QString MainWindow::findSiblingFolderVideo(const QString &currentPath, int offset, bool allowWrap) const {
    if (currentPath.isEmpty() || offset == 0) return QString();

    QFileInfo curInfo(currentPath);
    if (!curInfo.exists() || !curInfo.isFile()) return QString();

    static const QSet<QString> kVideoExts = {
        "mp4", "mkv", "avi", "mov", "webm", "flv", "wmv", "m4v", "ts", "m2ts",
        "mpg", "mpeg", "3gp", "ogv", "vob", "asf", "divx", "mts"
    };
    if (!kVideoExts.contains(curInfo.suffix().toLower())) {
        return QString();
    }

    QDir dir = curInfo.dir();
    QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::Readable, QDir::NoSort);
    QFileInfoList videos;
    for (const QFileInfo &fi : entries) {
        if (kVideoExts.contains(fi.suffix().toLower())) {
            videos.append(fi);
        }
    }
    if (videos.size() <= 1) return QString();

    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);

    std::sort(videos.begin(), videos.end(), [this, &collator](const QFileInfo &a, const QFileInfo &b) {
        switch (m_folderSortMode) {
            case 1: // Name (Reverse: Z-A)
                return collator.compare(a.fileName(), b.fileName()) > 0;
            case 2: // Date Modified (Oldest first)
                if (a.lastModified() != b.lastModified()) return a.lastModified() < b.lastModified();
                break;
            case 3: // Date Modified (Newest first)
                if (a.lastModified() != b.lastModified()) return a.lastModified() > b.lastModified();
                break;
            case 4: // File Size (Smallest first)
                if (a.size() != b.size()) return a.size() < b.size();
                break;
            case 5: // File Size (Largest first)
                if (a.size() != b.size()) return a.size() > b.size();
                break;
            default: // Name (Natural: 1, 2, 10)
                break;
        }
        return collator.compare(a.fileName(), b.fileName()) < 0;
    });

    QString curCanon = curInfo.canonicalFilePath();
    if (curCanon.isEmpty()) curCanon = curInfo.absoluteFilePath();

    int curIdx = -1;
    for (int i = 0; i < videos.size(); ++i) {
        QString candCanon = videos[i].canonicalFilePath();
        if (candCanon.isEmpty()) candCanon = videos[i].absoluteFilePath();
        if (candCanon == curCanon) {
            curIdx = i;
            break;
        }
    }
    if (curIdx < 0) return QString();

    int targetIdx = curIdx + offset;
    if (targetIdx < 0 || targetIdx >= videos.size()) {
        if (!allowWrap) return QString();
        targetIdx = ((targetIdx % videos.size()) + videos.size()) % videos.size();
        if (targetIdx == curIdx) return QString();
    }
    return videos[targetIdx].absoluteFilePath();
}

void MainWindow::playNext() {
    QString curFile = m_mpv ? m_mpv->getCurrentFile() : QString();
    if (curFile.isEmpty()) curFile = m_lastFinishedFile;
    auto curPlItem = m_playlistF8->getCurrentPlaylistItem();
    bool inActivePlaylist = !curPlItem.url.isEmpty() && curPlItem.url == curFile;

    if (inActivePlaylist) {
        auto item = m_playlistF8->getNextPlaylistItem();
        if (!item.url.isEmpty()) {
            playFile(item.url, item.title);
            return;
        }
    }

    QString nextVid = findSiblingFolderVideo(curFile, 1, m_folderLoop);
    if (!nextVid.isEmpty()) {
        playFile(nextVid);
        m_mpv->showOsdMessage(QString("Next in folder: %1").arg(QFileInfo(nextVid).fileName()), 2500);
        return;
    }

    if (!inActivePlaylist) {
        auto item = m_playlistF8->getNextPlaylistItem();
        if (!item.url.isEmpty()) {
            playFile(item.url, item.title);
        }
    }
}

void MainWindow::playPrev() {
    QString curFile = m_mpv ? m_mpv->getCurrentFile() : QString();
    if (curFile.isEmpty()) curFile = m_lastFinishedFile;
    auto curPlItem = m_playlistF8->getCurrentPlaylistItem();
    bool inActivePlaylist = !curPlItem.url.isEmpty() && curPlItem.url == curFile;

    if (inActivePlaylist) {
        auto item = m_playlistF8->getPrevPlaylistItem();
        if (!item.url.isEmpty()) {
            playFile(item.url, item.title);
            return;
        }
    }

    QString prevVid = findSiblingFolderVideo(curFile, -1, m_folderLoop);
    if (!prevVid.isEmpty()) {
        playFile(prevVid);
        m_mpv->showOsdMessage(QString("Previous in folder: %1").arg(QFileInfo(prevVid).fileName()), 2500);
        return;
    }

    if (!inActivePlaylist) {
        auto item = m_playlistF8->getPrevPlaylistItem();
        if (!item.url.isEmpty()) {
            playFile(item.url, item.title);
        }
    }
}

void MainWindow::onPlaybackFinished() {
    QString finishedFile = m_mpv->getCurrentFile();
    m_mpv->clearWatchLater();
    auto fa = m_mpv->getFinishAction();
    if (fa == MpvController::FinishAction::RepeatFile) {
        m_mpv->seek(0);
        m_mpv->play();
        return;
    }
    if (fa == MpvController::FinishAction::Stop) {
        m_lastFinishedFile.clear();
        m_lastFinishedTitle.clear();
        m_mpv->stop();
        m_controlBar->setPlayingState(false);
        m_controlBar->setTime(0, 0);
        m_seekBar->setTime(0);
        m_seekBar->setDuration(0);
        if (m_idlePlaceholder) {
            m_idlePlaceholder->show();
            m_idlePlaceholder->raise();
        }
        m_titleBar->setTitle("Pet Player");
        return;
    }
    if (fa == MpvController::FinishAction::Quit) {
        close();
        return;
    }
    if (fa == MpvController::FinishAction::Shutdown) {
        triggerSystemShutdown();
        close();
        return;
    }

    auto curPlItem = m_playlistF8->getCurrentPlaylistItem();
    bool inActivePlaylist = !curPlItem.url.isEmpty() && curPlItem.url == finishedFile;

    if (fa == MpvController::FinishAction::RepeatPlaylist) {
        if (!inActivePlaylist && m_autoPlayNextFolderVideo) {
            QString nextVid = findSiblingFolderVideo(finishedFile, 1, true);
            if (!nextVid.isEmpty()) {
                playFile(nextVid);
                m_mpv->showOsdMessage(QString("Auto-play next: %1").arg(QFileInfo(nextVid).fileName()), 2500);
                return;
            }
        }
        auto nextItem = m_playlistF8->getNextPlaylistItem();
        if (nextItem.url.isEmpty() && m_autoPlayNextFolderVideo) {
            QString nextVid = findSiblingFolderVideo(finishedFile, 1, true);
            if (!nextVid.isEmpty()) {
                playFile(nextVid);
                m_mpv->showOsdMessage(QString("Auto-play next: %1").arg(QFileInfo(nextVid).fileName()), 2500);
                return;
            }
        }
        if (nextItem.url.isEmpty() && m_playlistF8->getTotalCount() > 0) {
            m_playlistF8->setCurrentFile(m_playlistF8->getFiles().first());
            nextItem = m_playlistF8->getCurrentPlaylistItem();
        }
        if (!nextItem.url.isEmpty()) {
            playFile(nextItem.url, nextItem.title);
            return;
        }
    }

    // Default: PlayNext
    if (!inActivePlaylist) {
        if (m_autoPlayNextFolderVideo) {
            QString nextVid = findSiblingFolderVideo(finishedFile, 1, m_folderLoop);
            if (!nextVid.isEmpty()) {
                playFile(nextVid);
                m_mpv->showOsdMessage(QString("Auto-play next: %1").arg(QFileInfo(nextVid).fileName()), 2500);
                return;
            }
        }
    } else {
        auto nextItem = m_playlistF8->getNextPlaylistItem();
        if (!nextItem.url.isEmpty()) {
            playFile(nextItem.url, nextItem.title);
            return;
        }
        if (m_autoPlayNextFolderVideo) {
            QString nextVid = findSiblingFolderVideo(finishedFile, 1, m_folderLoop);
            if (!nextVid.isEmpty()) {
                playFile(nextVid);
                m_mpv->showOsdMessage(QString("Auto-play next: %1").arg(QFileInfo(nextVid).fileName()), 2500);
                return;
            }
        }
    }

    m_lastFinishedFile = finishedFile;
    m_lastFinishedTitle = m_currentMediaTitle;
    m_mpv->stop();
    m_controlBar->setPlayingState(false);
    m_controlBar->setTime(0, 0);
    m_seekBar->setTime(0);
    m_seekBar->setDuration(0);
    if (m_idlePlaceholder) {
        m_idlePlaceholder->show();
        m_idlePlaceholder->raise();
    }
    m_titleBar->setTitle("Pet Player");
}

void MainWindow::onTitleChanged(const QString &title) {
    if (!m_currentMediaTitle.isEmpty()) {
        m_titleBar->setTitle(m_currentMediaTitle);
        setWindowTitle(QString("Pet Player - %1").arg(m_currentMediaTitle));
        return;
    }
    if (!title.isEmpty() && !title.endsWith(".m3u8") && !title.endsWith(".m3u")) {
        m_titleBar->setTitle(title);
        setWindowTitle(QString("Pet Player - %1").arg(title));
    }
}

void MainWindow::onTimeChanged(double seconds) {
    m_seekBar->setTime(seconds);
    m_controlBar->setTime(seconds, m_mpv->getDuration());
}

void MainWindow::onDurationChanged(double seconds) {
    m_seekBar->setDuration(seconds);
    m_controlBar->setTime(m_mpv->getCurrentTime(), seconds);
}

void MainWindow::onVolumeChanged(double volume) {
    m_controlBar->setVolume(volume);
    m_mpv->showOsdMessage(QString("Volume: %1%").arg(static_cast<int>(volume)));
}

void MainWindow::onMuteChanged(bool muted) {
    m_controlBar->setMuted(muted);
    m_mpv->showOsdMessage(muted ? "Audio Muted" : "Audio Unmuted");
}

void MainWindow::onSpeedChanged(double speed) {
    m_mpv->showOsdMessage(QString("Speed: %1x").arg(speed, 0, 'f', 2));
}

void MainWindow::seekDelta(double seconds) {
    if (m_mpv->getDuration() > 0) {
        m_mpv->seek(seconds, true);
        QString sign = seconds > 0 ? "+" : "";
        m_mpv->showOsdMessage(QString("Jump: %1%2s").arg(sign).arg(seconds, 0, 'f', 1));
    }
}

void MainWindow::adjustVolume(int delta) {
    m_mpv->setVolume(m_mpv->getVolume() + delta);
}

void MainWindow::speedUp() {
    setSpeed(m_mpv->getSpeed() + 0.1);
}

void MainWindow::speedDown() {
    setSpeed(m_mpv->getSpeed() - 0.1);
}

void MainWindow::setSpeed(double speed) {
    m_mpv->setSpeed(speed);
}

void MainWindow::adjustSubDelay(double delta) {
    double d = m_mpv->getSubDelay() + delta;
    m_mpv->setSubDelay(d);
    m_mpv->showOsdMessage(QString("Subtitle Delay: %1s").arg(d, 0, 'f', 2));
}

void MainWindow::adjustAudioDelay(double delta) {
    double d = m_mpv->getAudioDelay() + delta;
    m_mpv->setAudioDelay(d);
    m_mpv->showOsdMessage(QString("Audio Delay: %1s").arg(d, 0, 'f', 2));
}

void MainWindow::toggleFullscreen() {
    static qint64 lastToggleTime = 0;
    qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - lastToggleTime < 250) {
        return;
    }
    lastToggleTime = now;

    if (!m_isFullscreen) {
        m_prevGeom = geometry();
        m_isFullscreen = true;
        if (m_titleBar) m_titleBar->hide();
        QScreen *scr = screen();
        if (!scr) scr = QGuiApplication::primaryScreen();
        if (scr) {
            setGeometry(scr->geometry());
        }
        showFullScreen();
        if (scr) {
            setGeometry(scr->geometry());
        }
        updateLayout();
        handleFullscreenHover(QCursor::pos());
        m_mpv->showOsdMessage("Fullscreen: ON");
    } else {
        exitFullscreen();
    }
}

void MainWindow::exitFullscreen() {
    if (m_isFullscreen) {
        m_isFullscreen = false;
        m_autohideTimer->stop();
        showNormal();
        if (!m_prevGeom.isNull() && m_prevGeom.isValid()) {
            setGeometry(m_prevGeom);
        }
        updateLayout();
        if (m_titleBar) m_titleBar->show();
        if (m_bottomBar) {
            m_bottomBar->show();
            m_bottomBar->raise();
        }
        m_videoWidget->setCursor(Qt::ArrowCursor);
        setCursor(Qt::ArrowCursor);
        m_mpv->setAspectRatio("-1");
        m_mpv->setPanAndScan(0.0);
        m_mpv->showOsdMessage("Fullscreen: OFF");
    }
}

void MainWindow::toggleFullscreenKeepAspect() {
    m_mpv->setAspectRatio("-1");
    m_mpv->setPanAndScan(0.0);
    toggleFullscreen();
}

void MainWindow::toggleFullscreenStretch() {
    QScreen *sc = screen();
    if (!sc) sc = QGuiApplication::primaryScreen();
    if (sc && sc->geometry().height() > 0) {
        double screenAspect = static_cast<double>(sc->geometry().width()) / sc->geometry().height();
        m_mpv->setAspectRatio(QString::number(screenAspect, 'f', 4));
    }
    toggleFullscreen();
}

void MainWindow::toggleFullscreenCustom() {
    m_mpv->setAspectRatio("-1");
    m_mpv->setPanAndScan(1.0);
    toggleFullscreen();
}

void MainWindow::toggleFullscreenNextScreen() {
    auto screens = QGuiApplication::screens();
    if (screens.size() > 1) {
        int curIdx = 0;
        QScreen *cur = screen();
        for (int i = 0; i < screens.size(); ++i) {
            if (screens[i] == cur) { curIdx = i; break; }
        }
        int nextIdx = (curIdx + 1) % screens.size();
        QScreen *target = screens[nextIdx];
        if (m_isFullscreen) {
            showNormal();
            setGeometry(target->geometry());
            showFullScreen();
            setGeometry(target->geometry());
            updateLayout();
            m_mpv->setWindowId(m_videoWidget->getSurfaceWinId());
        } else {
            m_prevGeom = geometry();
            m_isFullscreen = true;
            if (m_titleBar) m_titleBar->hide();
            setGeometry(target->geometry());
            showFullScreen();
            setGeometry(target->geometry());
            updateLayout();
            m_mpv->setWindowId(m_videoWidget->getSurfaceWinId());
            handleFullscreenHover(QCursor::pos());
        }
        m_mpv->showOsdMessage(QString("Fullscreen on Display %1").arg(nextIdx + 1));
    } else {
        toggleFullscreen();
    }
}

void MainWindow::toggleBorderless() {
    if (!m_isBorderlessFullscreen) {
        m_prevGeom = geometry();
        m_isBorderlessFullscreen = true;
        if (m_titleBar) m_titleBar->hide();
        showFullScreen();
        updateLayout();
        handleFullscreenHover(QCursor::pos());
        m_mpv->showOsdMessage("Borderless Fullscreen: ON");
    } else {
        m_isBorderlessFullscreen = false;
        m_autohideTimer->stop();
        showNormal();
        setGeometry(m_prevGeom);
        updateLayout();
        if (m_titleBar) m_titleBar->show();
        if (m_bottomBar) {
            m_bottomBar->show();
            m_bottomBar->raise();
        }
        m_videoWidget->setCursor(Qt::ArrowCursor);
        setCursor(Qt::ArrowCursor);
        m_mpv->showOsdMessage("Borderless Fullscreen: OFF");
    }
}

void MainWindow::toggleControlPanel() {
    if (m_panelF7->isVisible()) {
        m_panelF7->hide();
    } else {
        QScreen *scr = screen();
        if (!scr) scr = QGuiApplication::screenAt(pos());
        if (!scr) scr = QGuiApplication::primaryScreen();
        QRect avail = scr ? scr->availableGeometry() : QRect(0, 0, 1920, 1080);
        int targetX = x() + width() + 4;
        int targetY = y();
        if (targetX + m_panelF7->width() > avail.right()) {
            targetX = std::max(avail.left(), x() - m_panelF7->width() - 4);
        }
        targetY = std::clamp(targetY, avail.top(), std::max(avail.top(), avail.bottom() - m_panelF7->height()));
        m_panelF7->move(targetX, targetY);
        m_panelF7->show();
        m_panelF7->raise();
    }
}

void MainWindow::togglePlaylist() {
    if (m_playlistF8->isVisible()) {
        m_playlistF8->hide();
    } else {
        QScreen *scr = screen();
        if (!scr) scr = QGuiApplication::screenAt(pos());
        if (!scr) scr = QGuiApplication::primaryScreen();
        QRect avail = scr ? scr->availableGeometry() : QRect(0, 0, 1920, 1080);
        int targetX = x() + width() + 4;
        int targetY = y();
        if (targetX + m_playlistF8->width() > avail.right()) {
            targetX = std::max(avail.left(), x() - m_playlistF8->width() - 4);
        }
        targetY = std::clamp(targetY, avail.top(), std::max(avail.top(), avail.bottom() - m_playlistF8->height()));
        m_playlistF8->move(targetX, targetY);
        m_playlistF8->show();
        m_playlistF8->raise();
    }
}

void MainWindow::setWindowPreset(double scale) {
    if (m_isFullscreen) exitFullscreen();
    QScreen *scr = screen();
    if (!scr) scr = QGuiApplication::screenAt(pos());
    if (!scr) scr = QGuiApplication::primaryScreen();
    if (!scr) return;
    QRect avail = scr->availableGeometry();

    const int chromeH = (m_titleBar ? m_titleBar->height() : 30) + (m_bottomBar ? m_bottomBar->height() : 64);

    if (scale == 0.0) { // Fit to screen (5)
        setGeometry(avail);
        m_mpv->showOsdMessage("Fit to Screen");
        return;
    }

    if (scale == -1.0) { // Maximize to Desktop / Restore (6)
        if (isMaximized()) showNormal();
        else showMaximized();
        m_mpv->showOsdMessage(isMaximized() ? "Window: Maximized" : "Window: Normal");
        return;
    }

    if (scale == -4.0) { // Maximize Fill Screen (7)
        setGeometry(avail);
        m_mpv->showOsdMessage("Window: Maximize Fill Screen");
        return;
    }

    if (scale == -2.0) { // Fit to video aspect ratio (8)
        double vidW = m_mpv->getPropertyDouble("dwidth");
        double vidH = m_mpv->getPropertyDouble("dheight");
        if (vidW > 0 && vidH > 0) {
            int newH = static_cast<int>(width() * (vidH / vidW)) + chromeH;
            resize(width(), std::min(newH, avail.height()));
            m_mpv->showOsdMessage("Fit to Video Aspect Ratio");
        }
        return;
    }

    if (scale == -3.0) { // Custom size (9)
        resize(1280, 720 + chromeH);
        m_mpv->showOsdMessage("Window Size: 1280x720");
        return;
    }

    // Proportional to Desktop (Alt+1 to Alt+4: 0.30, 0.45, 0.60, 0.75)
    if (scale < 0.9 && scale > 0.1 && scale != 0.5) {
        int targetW = static_cast<int>(avail.width() * scale);
        int targetH = static_cast<int>(avail.height() * scale);
        resize(targetW, targetH);
        m_mpv->showOsdMessage(QString("Window Size: %1% Desktop").arg(static_cast<int>(scale * 100)));
        return;
    }

    // Video multiples (1 to 4: 0.5x, 1.0x, 1.5x, 2.0x)
    double vidW = m_mpv->getPropertyDouble("dwidth");
    double vidH = m_mpv->getPropertyDouble("dheight");
    if (vidW <= 0 || vidH <= 0) {
        vidW = 854;
        vidH = 480;
    }
    int targetW = static_cast<int>(vidW * scale);
    int targetH = static_cast<int>(vidH * scale) + chromeH;
    targetW = std::min(targetW, avail.width());
    targetH = std::min(targetH, avail.height());
    resize(targetW, targetH);
    m_mpv->showOsdMessage(QString("Window Size: %1x").arg(scale, 0, 'f', 1));
}

void MainWindow::adjustWindowScale(double factor) {
    if (m_isFullscreen) return;
    QScreen *scr = screen();
    if (!scr) scr = QGuiApplication::screenAt(pos());
    if (!scr) scr = QGuiApplication::primaryScreen();
    QRect avail = scr ? scr->availableGeometry() : QRect(0, 0, 1920, 1080);
    int w = std::clamp(static_cast<int>(width() * factor), minimumWidth(), avail.width());
    int h = std::clamp(static_cast<int>(height() * factor), minimumHeight(), avail.height());
    resize(w, h);
    m_mpv->showOsdMessage(QString("Window Size: %1x%2").arg(w).arg(h));
}

void MainWindow::moveWindowPreset(int cornerOrSide) {
    if (m_isFullscreen) return;
    QScreen *scr = screen();
    if (!scr) scr = QGuiApplication::primaryScreen();
    if (!scr) return;
    QRect avail = scr->availableGeometry();
    int curW = width();
    int curH = height();

    switch (cornerOrSide) {
        case 0:
            move(avail.x() + (avail.width() - curW) / 2, avail.y() + (avail.height() - curH) / 2);
            m_mpv->showOsdMessage("Window: Center");
            break;
        case 1:
            move(avail.x(), avail.y());
            m_mpv->showOsdMessage("Window: Top-Left");
            break;
        case 2:
            move(avail.right() - curW, avail.y());
            m_mpv->showOsdMessage("Window: Top-Right");
            break;
        case 3:
            move(avail.x(), avail.bottom() - curH);
            m_mpv->showOsdMessage("Window: Bottom-Left");
            break;
        case 4:
            move(avail.right() - curW, avail.bottom() - curH);
            m_mpv->showOsdMessage("Window: Bottom-Right");
            break;
        case 5:
            move(x() - 40, y());
            break;
        case 6:
            move(x() + 40, y());
            break;
        case 7:
            move(x(), y() - 40);
            break;
        case 8:
            move(x(), y() + 40);
            break;
    }
}

void MainWindow::openPreferences() {
    m_prefF5->show();
    m_prefF5->raise();
    m_prefF5->activateWindow();
}

void MainWindow::openFileDialog() {
    QStringList files = QFileDialog::getOpenFileNames(
        this,
        "Open Media File(s)",
        "",
        "Media Files (*.mp4 *.mkv *.avi *.mov *.mp3 *.flac *.wav *.webm *.wmv *.m4v *.mpg *.ts *.iso);;All Files (*.*)"
    );
    if (!files.isEmpty()) {
        m_playlistF8->addFiles(files);
        playFile(files.first());
    }
}

void MainWindow::openFolderDialog() {
    QString folder = QFileDialog::getExistingDirectory(this, "Open Folder");
    if (!folder.isEmpty()) {
        m_playlistF8->addFolder(folder);
        QString next = m_playlistF8->getNextFile();
        if (!next.isEmpty()) playFile(next);
    }
}

void MainWindow::openUrlDialog() {
    OpenUrlDialog dlg(this);
    connect(&dlg, &OpenUrlDialog::urlEntered, this, [this](const QString &url) {
        playFile(url);
    });
    dlg.exec();
}

void MainWindow::openFromClipboard() {
    QString text = QApplication::clipboard()->text().trimmed();
    if (!text.isEmpty()) {
        if (isM3uPathOrUrl(text)) {
            m_mpv->showOsdMessage(QString("Loading Playlist from Clipboard..."));
            loadAndPlayM3u(text);
        } else {
            playFile(text);
            m_mpv->showOsdMessage(QString("Opened from Clipboard"));
        }
    }
}

void MainWindow::copyCurrentTimeToClipboard() {
    QString timeStr = PetPlayerTheme::formatTime(m_mpv->getCurrentTime());
    QApplication::clipboard()->setText(timeStr);
    m_mpv->showOsdMessage(QString("Copied Time: %1").arg(timeStr));
}

void MainWindow::openGotoTimeDialog() {
    GoToTimeDialog dlg(m_mpv->getCurrentTime(), m_mpv->getDuration(), this);
    connect(&dlg, &GoToTimeDialog::timeEntered, [this](double t) { m_mpv->seek(t, false); });
    dlg.exec();
}

void MainWindow::openCodecInfoDialog() {
    auto *dlg = new CodecInfoDialog(m_mpv->getCurrentFile(), m_mpv->getDuration(), m_mpv, nullptr);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setAttribute(Qt::WA_QuitOnClose, false);
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

void MainWindow::openBookmarkDialog() {
    if (!m_bookmarkDlg) {
        m_bookmarkDlg = new BookmarkDialog(m_mpv, nullptr);
        m_bookmarkDlg->setAttribute(Qt::WA_QuitOnClose, false);
    }
    if (m_bookmarkDlg->isVisible()) {
        m_bookmarkDlg->hide();
    } else {
        m_bookmarkDlg->refreshTable();
        m_bookmarkDlg->show();
        m_bookmarkDlg->raise();
        m_bookmarkDlg->activateWindow();
    }
}

void MainWindow::openSubtitleExplorerDialog() {
    SubtitleExplorerDialog dlg(m_mpv, this);
    dlg.exec();
}

void MainWindow::openOnlineSubtitlesDialog() {
    OpenSubtitlesDialog dlg(m_mpv, this);
    dlg.exec();
}

void MainWindow::showStreamSelectorMenu() {
    if (!m_controlBar || !m_controlBar->streamButton() || !m_mpv) return;

    auto *menu = new QMenu(this);
    menu->setStyleSheet(
        "QMenu {"
        "  background-color: #2b2b2b;"
        "  color: #dddddd;"
        "  border: 1px solid #444444;"
        "  padding: 4px;"
        "  font-family: 'Segoe UI', 'Noto Sans', sans-serif;"
        "  font-size: 12px;"
        "}"
        "QMenu::item {"
        "  padding: 4px 22px 4px 6px;"
        "  border-radius: 2px;"
        "}"
        "QMenu::item:selected {"
        "  background-color: #0078d7;"
        "  color: #ffffff;"
        "}"
        "QMenu::separator {"
        "  height: 1px;"
        "  background: #3e3e3e;"
        "  margin: 4px 2px;"
        "}"
    );

    auto makeDotIcon = [](bool active) -> QIcon {
        QPixmap px(14, 14);
        px.fill(Qt::transparent);
        if (active) {
            QPainter p(&px);
            p.setRenderHint(QPainter::Antialiasing);
            p.setBrush(QColor(0, 140, 255)); // Bright blue active-stream indicator bullet
            p.setPen(Qt::NoPen);
            p.drawEllipse(3, 3, 7, 7);
        }
        return QIcon(px);
    };

    QList<TrackInfo> allTracks = m_mpv->getTracks();

    // 1. Audio Streams Section
    QList<TrackInfo> audioTracks;
    for (const auto &t : allTracks) {
        if (t.type == "audio") audioTracks.append(t);
    }

    if (audioTracks.isEmpty()) {
        auto *act = menu->addAction("No Audio Streams");
        act->setEnabled(false);
    } else {
        for (const auto &t : audioTracks) {
            QString lang = t.lang.trimmed();
            if (lang.isEmpty()) lang = "Unknown";
            else lang[0] = lang[0].toUpper();

            QString label = QString("%1 (Audio %2)").arg(lang).arg(t.id);
            if (!t.title.isEmpty() && t.title.toLower() != lang.toLower()) {
                label += QString(" [%1]").arg(t.title);
            }
            if (t.isDefault) label += " <Default>";

            QStringList details;
            if (!t.codec.isEmpty()) {
                QString c = t.codec.toUpper();
                if (c == "EAC3") c = "Dolby Digital Plus";
                else if (c == "AC3") c = "Dolby Digital";
                details << c;
            }
            if (t.samplerate > 0) details << QString("%1 kHz").arg(t.samplerate / 1000.0, 0, 'f', 1);
            if (t.channels > 0) details << QString("%1 ch").arg(t.channels);
            if (t.bitrate > 0) details << QString("%1 kbps").arg(t.bitrate / 1000);

            if (!details.isEmpty()) {
                label += " - " + details.join(", ");
            }

            auto *act = menu->addAction(makeDotIcon(t.isSelected), label);
            connect(act, &QAction::triggered, [this, id = t.id]() {
                m_mpv->setAudioTrack(id);
            });
        }
    }

    menu->addSeparator();

    // 2. Subtitle Streams Section
    QList<TrackInfo> subTracks;
    bool anySubSelected = false;
    for (const auto &t : allTracks) {
        if (t.type == "sub") {
            subTracks.append(t);
            if (t.isSelected) anySubSelected = true;
        }
    }

    // "Off" action
    bool isOff = !anySubSelected || (m_mpv->getSubtitleTrack() <= 0);
    auto *actOff = menu->addAction(makeDotIcon(isOff), "Off");
    connect(actOff, &QAction::triggered, [this]() {
        m_mpv->setSubtitleTrack(0);
    });

    for (const auto &t : subTracks) {
        QString lang = t.lang.trimmed();
        if (lang.isEmpty()) lang = "Unknown";
        else lang[0] = lang[0].toUpper();

        QString label = QString("*Text - %1").arg(lang);
        if (!t.title.isEmpty() && t.title.toLower() != lang.toLower()) {
            label += QString(", %1").arg(t.title);
        }
        QStringList flags;
        if (t.isDefault) flags << "Default";
        if (t.isForced) flags << "Forced";
        if (t.isExternal) flags << "External";
        if (!flags.isEmpty()) {
            label += QString(" <%1>").arg(flags.join(", "));
        }

        auto *act = menu->addAction(makeDotIcon(t.isSelected), label);
        connect(act, &QAction::triggered, [this, id = t.id]() {
            m_mpv->setSubtitleTrack(id);
        });
    }

    menu->addSeparator();

    // 3. Submenus
    auto *audioMenu = menu->addMenu("Select Audio Stream");
    audioMenu->setStyleSheet(menu->styleSheet());
    auto *actCycleA = audioMenu->addAction("Cycle Audio Track\tA");
    connect(actCycleA, &QAction::triggered, m_mpv, &MpvController::cycleAudioTrack);
    audioMenu->addSeparator();
    auto *actDelayMinusA = audioMenu->addAction("Audio Delay -0.1s\tShift+<");
    connect(actDelayMinusA, &QAction::triggered, [this]() { adjustAudioDelay(-0.1); });
    auto *actDelayPlusA = audioMenu->addAction("Audio Delay +0.1s\tShift+>");
    connect(actDelayPlusA, &QAction::triggered, [this]() { adjustAudioDelay(+0.1); });
    auto *actDelayResetA = audioMenu->addAction("Audio Delay Reset");
    connect(actDelayResetA, &QAction::triggered, [this]() { m_mpv->setAudioDelay(0.0); });
    audioMenu->addSeparator();
    auto *actEq = audioMenu->addAction("Equalizer && Audio Processing (F7)...");
    connect(actEq, &QAction::triggered, this, &MainWindow::toggleControlPanel);
    auto *actNorm = audioMenu->addAction("Audio Normalizer");
    actNorm->setCheckable(true);
    actNorm->setChecked(m_mpv->isNormalizerEnabled());
    connect(actNorm, &QAction::toggled, m_mpv, &MpvController::setNormalizerEnabled);
    auto *actCross = audioMenu->addAction("Crossfeed (Headphones)");
    actCross->setCheckable(true);
    actCross->setChecked(m_mpv->isCrossfeedEnabled());
    connect(actCross, &QAction::toggled, m_mpv, &MpvController::setCrossfeedEnabled);
    auto *actSpdif = audioMenu->addAction("S/PDIF Pass-through");
    actSpdif->setCheckable(true);
    actSpdif->setChecked(m_mpv->isAudioSpdif());
    connect(actSpdif, &QAction::toggled, m_mpv, &MpvController::setAudioSpdif);

    auto *subMenu = menu->addMenu("Add/Select Subtitles");
    subMenu->setStyleSheet(menu->styleSheet());
    auto *actLoadSub = subMenu->addAction("Load External Subtitle...\tAlt+O");
    connect(actLoadSub, &QAction::triggered, [this]() {
        QString f = QFileDialog::getOpenFileName(this, "Load Subtitle File", "", "Subtitles (*.srt *.ass *.ssa *.vtt *.sub);;All Files (*.*)");
        if (!f.isEmpty()) m_mpv->loadExternalSub(f);
    });
    auto *actSubExp = subMenu->addAction("Subtitle Explorer...\tAlt+E");
    connect(actSubExp, &QAction::triggered, this, &MainWindow::openSubtitleExplorerDialog);
    auto *actOnlineSub = subMenu->addAction("Online Subtitle Search (SubDL, Wyzie, YTS, Shooter)...\tCtrl+Alt+O");
    connect(actOnlineSub, &QAction::triggered, this, &MainWindow::openOnlineSubtitlesDialog);
    auto *actWhisper = subMenu->addAction("AI Speech-to-Text Subtitle Generator (Whisper)...");
    connect(actWhisper, &QAction::triggered, this, &MainWindow::openWhisperDialog);
    subMenu->addSeparator();
    auto *actSubVis = subMenu->addAction("Show/Hide Subtitles\tAlt+H");
    connect(actSubVis, &QAction::triggered, [this]() {
        m_mpv->setSubVisibility(m_mpv->getSubtitleTrack() > 0 ? false : true);
    });
    auto *actDelayMinusS = subMenu->addAction("Subtitle Delay -0.1s\t<");
    connect(actDelayMinusS, &QAction::triggered, [this]() { adjustSubDelay(-0.1); });
    auto *actDelayPlusS = subMenu->addAction("Subtitle Delay +0.1s\t>");
    connect(actDelayPlusS, &QAction::triggered, [this]() { adjustSubDelay(+0.1); });
    auto *actDelayMinusS5 = subMenu->addAction("Subtitle Delay -0.5s\tCtrl+<");
    connect(actDelayMinusS5, &QAction::triggered, [this]() { adjustSubDelay(-0.5); });
    auto *actDelayPlusS5 = subMenu->addAction("Subtitle Delay +0.5s\tCtrl+>");
    connect(actDelayPlusS5, &QAction::triggered, [this]() { adjustSubDelay(+0.5); });
    auto *actDelayResetS = subMenu->addAction("Subtitle Delay Reset\t/");
    connect(actDelayResetS, &QAction::triggered, [this]() { m_mpv->setSubDelay(0.0); });

    // Anchor popup right above stream selector button
    QPoint btnPos = m_controlBar->streamButton()->mapToGlobal(QPoint(0, 0));
    menu->adjustSize();
    int menuH = menu->sizeHint().height();
    int posX = std::max(0, btnPos.x() - (menu->sizeHint().width() / 2) + 10);
    int posY = btnPos.y() - menuH - 2;
    menu->exec(QPoint(posX, posY));
    delete menu;
}

void MainWindow::openWhisperDialog() {
    WhisperSubtitlesDialog dlg(m_mpv, this);
    dlg.exec();
}

void MainWindow::openVideoRecordDialog() {
    if (!m_recordDlg) {
        m_recordDlg = new VideoRecordDialog(m_mpv, nullptr);
        m_recordDlg->setAttribute(Qt::WA_QuitOnClose, false);
    }
    if (m_recordDlg->isVisible()) {
        m_recordDlg->hide();
    } else {
        m_recordDlg->refreshOutputPath();
        QScreen *scr = screen();
        if (!scr) scr = QGuiApplication::screenAt(pos());
        if (!scr) scr = QGuiApplication::primaryScreen();
        QRect avail = scr ? scr->availableGeometry() : QRect(0, 0, 1920, 1080);
        int targetX = x() + (width() - m_recordDlg->width()) / 2;
        int targetY = y() + (height() - m_recordDlg->height()) / 2;
        targetX = std::clamp(targetX, avail.left(), std::max(avail.left(), avail.right() - m_recordDlg->width()));
        targetY = std::clamp(targetY, avail.top(), std::max(avail.top(), avail.bottom() - m_recordDlg->height()));
        m_recordDlg->move(targetX, targetY);
        m_recordDlg->show();
        m_recordDlg->raise();
        m_recordDlg->activateWindow();
    }
}

void MainWindow::openThumbnailSheetDialog() {
    ThumbnailSheetDialog dlg(m_mpv, this);
    dlg.exec();
}

bool MainWindow::isSleepTimerActive() const {
    return m_sleepTimer && m_sleepTimer->isActive();
}

int MainWindow::getSleepTimerRemainingMinutes() const {
    if (!isSleepTimerActive()) return 0;
    qint64 msLeft = QDateTime::currentDateTime().msecsTo(m_sleepTimerTarget);
    if (msLeft < 0) return 0;
    return static_cast<int>(std::ceil(msLeft / 60000.0));
}

void MainWindow::cancelSleepTimer() {
    if (m_sleepTimer) m_sleepTimer->stop();
    m_sleepTimerTarget = QDateTime();
    if (m_mpv) m_mpv->showOsdMessage("Sleep Timer: Cancelled");
}

void MainWindow::openSleepTimerDialog() {
    bool active = isSleepTimerActive();
    int rem = getSleepTimerRemainingMinutes();
    SleepTimerDialog dlg(active, rem, this);
    connect(&dlg, &SleepTimerDialog::sleepActionTriggered, this, &MainWindow::onSleepTimerAction);
    connect(&dlg, &SleepTimerDialog::cancelTimerRequested, this, &MainWindow::cancelSleepTimer);
    dlg.exec();
}

void MainWindow::onSleepTimerAction(int actionType, int minutes) {
    m_sleepAction = actionType;
    m_sleepTimer->stop();
    m_sleepTimerTarget = QDateTime::currentDateTime().addSecs(minutes * 60);
    m_sleepTimer->start(minutes * 60 * 1000);
    m_mpv->showOsdMessage(QString("Sleep Timer: %1 min").arg(minutes));
}

void MainWindow::startShutdownCountdown(int actionType) {
    m_sleepTimerTarget = QDateTime();
    if (actionType == 0) {
        close();
        return;
    }

    ShutdownCountdownDialog dlg(actionType, 30, this);
    connect(&dlg, &ShutdownCountdownDialog::countdownExpired, this, [this, actionType]() {
        if (actionType == 1) {
            QProcess::startDetached("systemctl", {"suspend"});
        } else if (actionType == 2) {
            triggerSystemShutdown();
        }
    });
    connect(&dlg, &ShutdownCountdownDialog::countdownAborted, this, [this]() {
        if (m_mpv) m_mpv->showOsdMessage("Auto-shutdown aborted");
    });
    dlg.exec();
}

void MainWindow::openCaptureDeviceDialog() {
    CaptureDeviceDialog dlg(this);
    connect(&dlg, &CaptureDeviceDialog::deviceSelected, this, [this](const QString &dev) {
        playFile(dev);
    });
    dlg.exec();
}

void MainWindow::takeScreenshot() {
    QSettings s("PetPlayerLinux", "PetPlayer");
    QString defaultDir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    QString dir = s.value("capture/saveDir", defaultDir).toString();
    if (dir.isEmpty()) dir = defaultDir;
    QDir().mkpath(dir);

    int fmtIdx = s.value("capture/formatIndex", 0).toInt();
    QString ext = "png";
    if (fmtIdx == 1) ext = "jpg";
    else if (fmtIdx == 2) ext = "webp";

    QString timestamp = QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss_zzz");
    QString path = QString("%1/PetPlayer_%2.%3").arg(dir, timestamp, ext);
    m_mpv->takeScreenshot(path);
    m_mpv->showOsdMessage(QString("Screenshot: %1").arg(QFileInfo(path).fileName()));
}

void MainWindow::handleFullscreenHover(const QPoint &globalPt) {
    if (!m_isFullscreen && !m_isBorderlessFullscreen) return;

    if (QApplication::activePopupWidget() || QApplication::activeModalWidget()) {
        return;
    }

    if (QApplication::mouseButtons() != Qt::NoButton) {
        return;
    }

    QPoint pt = mapFromGlobal(globalPt);
    const int titleH = 30;
    const int bottomH = 64;
    int h = height();
    int w = width();

    bool inTop = (pt.y() >= 0 && pt.y() <= titleH && pt.x() >= 0 && pt.x() <= w);
    bool inBottom = (pt.y() >= h - bottomH && pt.y() <= h && pt.x() >= 0 && pt.x() <= w);

    if (inTop) {
        if (m_titleBar) {
            if (!m_titleBar->isVisible()) m_titleBar->show();
            m_titleBar->raise();
        }
        if (m_bottomBar && m_bottomBar->isVisible()) {
            m_bottomBar->hide();
        }
        m_autohideTimer->stop();
        setCursor(Qt::ArrowCursor);
        if (m_videoWidget) m_videoWidget->setCursor(Qt::ArrowCursor);
    } else if (inBottom) {
        if (m_bottomBar) {
            if (!m_bottomBar->isVisible()) m_bottomBar->show();
            m_bottomBar->raise();
        }
        if (m_titleBar && m_titleBar->isVisible()) {
            m_titleBar->hide();
        }
        m_autohideTimer->stop();
        setCursor(Qt::ArrowCursor);
        if (m_videoWidget) m_videoWidget->setCursor(Qt::ArrowCursor);
    } else {
        if (m_titleBar && m_titleBar->isVisible()) {
            m_titleBar->hide();
        }
        if (m_bottomBar && m_bottomBar->isVisible()) {
            m_bottomBar->hide();
        }
        setCursor(Qt::ArrowCursor);
        if (m_videoWidget) m_videoWidget->setCursor(Qt::ArrowCursor);
        m_autohideTimer->start(2000);
    }
}

void MainWindow::onUserActivity() {
    if (m_isFullscreen || m_isBorderlessFullscreen) {
        handleFullscreenHover(QCursor::pos());
    } else {
        if (m_videoWidget) m_videoWidget->setCursor(Qt::ArrowCursor);
        setCursor(Qt::ArrowCursor);
    }
}

void MainWindow::hideControlsInFullscreen() {
    if (m_isFullscreen || m_isBorderlessFullscreen) {
        if (QApplication::activePopupWidget() || QApplication::activeModalWidget() || QApplication::mouseButtons() != Qt::NoButton) {
            m_autohideTimer->start(2000);
            return;
        }
        QPoint pt = mapFromGlobal(QCursor::pos());
        const int titleH = 30;
        const int bottomH = 64;
        int h = height();
        int w = width();
        bool inTop = (pt.y() >= 0 && pt.y() <= titleH && pt.x() >= 0 && pt.x() <= w);
        bool inBottom = (pt.y() >= h - bottomH && pt.y() <= h && pt.x() >= 0 && pt.x() <= w);
        if (inTop || inBottom) {
            return;
        }
        if (m_titleBar) m_titleBar->hide();
        if (m_bottomBar) m_bottomBar->hide();
        if (m_videoWidget) m_videoWidget->setCursor(Qt::BlankCursor);
        setCursor(Qt::BlankCursor);
    }
}

// Resizing
int MainWindow::calcResizeEdge(const QPoint &globalPt) {
    QPoint pt = mapFromGlobal(globalPt);
    const int b = 8;
    int edge = 0;
    if (pt.x() >= -2 && pt.x() < b) edge |= 1;
    else if (pt.x() >= width() - b && pt.x() <= width() + 2) edge |= 2;

    if (pt.y() >= -2 && pt.y() < b) edge |= 4;
    else if (pt.y() >= height() - b && pt.y() <= height() + 2) edge |= 8;

    return edge;
}

void MainWindow::updateCursorForEdge(int edge, QWidget *sourceWidget) {
    if (edge != 0) {
        QCursor cur;
        if (edge == 1 || edge == 2) cur = Qt::SizeHorCursor;
        else if (edge == 4 || edge == 8) cur = Qt::SizeVerCursor;
        else if (edge == 5 || edge == 10) cur = Qt::SizeFDiagCursor;
        else if (edge == 6 || edge == 9) cur = Qt::SizeBDiagCursor;
        else cur = Qt::ArrowCursor;

        setCursor(cur);
        if (sourceWidget) {
            sourceWidget->setCursor(cur);
        }
        m_cursorIsResize = true;
    } else {
        unsetCursor();
        if (sourceWidget) {
            sourceWidget->unsetCursor();
        }
        m_cursorIsResize = false;
    }
}

void MainWindow::performResize(const QPoint &globalPt) {
    QPoint delta = globalPt - m_dragStartPos;
    QRect g = m_dragStartGeom;
    const int minW = 320;
    const int minH = 200;

    if (m_resizeEdge & 1) { // Left
        int newLeft = m_dragStartGeom.left() + delta.x();
        if (m_dragStartGeom.right() - newLeft + 1 >= minW) {
            g.setLeft(newLeft);
        } else {
            g.setLeft(m_dragStartGeom.right() - minW + 1);
        }
    } else if (m_resizeEdge & 2) { // Right
        int newRight = m_dragStartGeom.right() + delta.x();
        if (newRight - m_dragStartGeom.left() + 1 >= minW) {
            g.setRight(newRight);
        } else {
            g.setRight(m_dragStartGeom.left() + minW - 1);
        }
    }

    if (m_resizeEdge & 4) { // Top
        int newTop = m_dragStartGeom.top() + delta.y();
        if (m_dragStartGeom.bottom() - newTop + 1 >= minH) {
            g.setTop(newTop);
        } else {
            g.setTop(m_dragStartGeom.bottom() - minH + 1);
        }
    } else if (m_resizeEdge & 8) { // Bottom
        int newBottom = m_dragStartGeom.bottom() + delta.y();
        if (newBottom - m_dragStartGeom.top() + 1 >= minH) {
            g.setBottom(newBottom);
        } else {
            g.setBottom(m_dragStartGeom.top() + minH - 1);
        }
    }

    setGeometry(g);
}

void MainWindow::showContextMenu(const QPoint &globalPos) {
    if (!m_contextMenu) return;
    QPoint pt = globalPos.isNull() ? QCursor::pos() : globalPos;
    QTimer::singleShot(0, this, [this, pt]() {
        m_contextMenu->popup(pt);
    });
}

void MainWindow::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && !isMaximized() && !m_isFullscreen) {
        int edge = calcResizeEdge(event->globalPosition().toPoint());
        if (edge != 0) {
            m_resizing = true;
            m_resizeEdge = edge;
            m_dragStartPos = event->globalPosition().toPoint();
            m_dragStartGeom = geometry();
            grabMouse();
            event->accept();
            return;
        } else {
            m_draggingWindow = true;
            m_dragStartPos = event->globalPosition().toPoint() - pos();
            event->accept();
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

void MainWindow::mouseMoveEvent(QMouseEvent *event) {
    if (!isMaximized() && !m_isFullscreen) {
        if (m_resizing) {
            performResize(event->globalPosition().toPoint());
            event->accept();
            return;
        } else if (m_draggingWindow && (event->buttons() & Qt::LeftButton)) {
            move(event->globalPosition().toPoint() - m_dragStartPos);
            event->accept();
            return;
        } else {
            updateCursorForEdge(calcResizeEdge(event->globalPosition().toPoint()));
        }
    }
}

void MainWindow::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        if (m_resizing) {
            m_resizing = false;
            m_resizeEdge = 0;
            releaseMouse();
        }
        m_draggingWindow = false;
        unsetCursor();
        m_cursorIsResize = false;
        event->accept();
        return;
    } else if (event->button() == Qt::RightButton) {
        showContextMenu(event->globalPosition().toPoint());
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void MainWindow::contextMenuEvent(QContextMenuEvent *event) {
    showContextMenu(event->globalPos());
    event->accept();
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent *event) {
    const auto urls = event->mimeData()->urls();
    QStringList files;
    for (const auto &u : urls) {
        if (u.isLocalFile()) files.append(u.toLocalFile());
        else if (!u.toString().isEmpty()) files.append(u.toString());
    }
    if (!files.isEmpty()) {
        playFile(files.first());
        event->acceptProposedAction();
    }
}

void MainWindow::changeEvent(QEvent *event) {
    if (event->type() == QEvent::WindowStateChange) {
        if (m_pauseOnMinimize) {
            if (isMinimized()) {
                if (m_isPlaying) {
                    m_wasPlayingBeforeMinimize = true;
                    m_mpv->pause();
                }
            } else if (m_wasPlayingBeforeMinimize) {
                m_wasPlayingBeforeMinimize = false;
                m_mpv->play();
            }
        }
    }
    QWidget::changeEvent(event);
}

void MainWindow::keyPressEvent(QKeyEvent *event) {
    QWidget::keyPressEvent(event);
}

void MainWindow::onVideoSingleClicked() {
    if (m_mouseLeftClick == 0) {
        m_mpv->togglePause();
    } else if (m_mouseLeftClick == 1) {
        toggleFullscreen();
    }
}

void MainWindow::onVideoDoubleClicked() {
    if (m_mouseLeftDblClick == 0) {
        toggleFullscreen();
    } else if (m_mouseLeftDblClick == 1) {
        toggleBorderless();
    } else if (m_mouseLeftDblClick == 2) {
        m_mpv->togglePause();
    }
}

void MainWindow::onVideoWheel(int delta) {
    if (m_mpv && m_mpv->is360Vr()) {
        m_mpv->adjustVrFov(delta > 0 ? -5.0 : 5.0);
        return;
    }
    if (m_mouseWheel == 0) {
        adjustVolume(delta > 0 ? 2 : -2);
    } else if (m_mouseWheel == 1) {
        seekDelta(delta > 0 ? m_seekStep : -m_seekStep);
    } else if (m_mouseWheel == 2) {
        m_mpv->adjustZoom(delta > 0 ? 0.05 : -0.05);
    }
}

void MainWindow::onLoadFailed(const QString &file, const QString &reason) {
    if (m_playlistF8) {
        m_playlistF8->markChannelFailed(file, reason);
    }
    QString fname = m_currentMediaTitle.isEmpty() ? QFileInfo(file).fileName() : m_currentMediaTitle;
    if (fname.isEmpty()) fname = file;

    // Resilient failover for IPTV / multi-item playlists
    int total = m_playlistF8->getTotalCount();
    if (total > 1 && m_consecutiveLoadFailures < 10) {
        m_consecutiveLoadFailures++;
        m_mpv->showOsdMessage(QString("Stream offline: %1. Auto-skipping...").arg(fname), 2500);
        QTimer::singleShot(600, this, [this]() {
            playNext();
        });
        return;
    }

    m_consecutiveLoadFailures = 0;
    m_mpv->showOsdMessage(QString("Playback Failed: %1 (%2)").arg(fname, reason), 4000);

    m_mpv->stop();
    m_controlBar->setPlayingState(false);
    m_controlBar->setTime(0, 0);
    m_seekBar->setTime(0);
    m_seekBar->setDuration(0);

    auto item = m_playlistF8->getNextPlaylistItem();
    if (!item.url.isEmpty() && item.url != file) {
        playFile(item.url, item.title);
    } else {
        if (m_idlePlaceholder) {
            m_idlePlaceholder->show();
            m_idlePlaceholder->raise();
        }
        m_titleBar->setTitle("Pet Player");
    }
}

bool MainWindow::isM3uPathOrUrl(const QString &pathOrUrl) {
    QString p = pathOrUrl.trimmed();
    if (p.isEmpty()) return false;

    // Local file check
    if (QFile::exists(p)) {
        QFileInfo fi(p);
        QString ext = fi.suffix().toLower();
        if (ext == "m3u" || ext == "m3u8" || ext == "pls") return true;
        QFile f(p);
        if (f.open(QIODevice::ReadOnly)) {
            QByteArray head = f.read(512);
            f.close();
            if (head.contains("#EXTM3U") || head.contains("#EXTINF") || head.contains("[playlist]")) {
                return true;
            }
        }
        return false;
    }

    // Remote URL check
    if (p.startsWith("http://", Qt::CaseInsensitive) || p.startsWith("https://", Qt::CaseInsensitive)) {
        QUrl u(p);
        QString path = u.path().toLower();
        if (path.endsWith(".m3u") || path.endsWith(".m3u8") || path.endsWith(".pls")) {
            return true;
        }
        if (p.contains("type=m3u", Qt::CaseInsensitive) || p.contains(".m3u8?", Qt::CaseInsensitive) || p.contains(".m3u?", Qt::CaseInsensitive)) {
            return true;
        }
    }
    return false;
}

void MainWindow::loadAndPlayM3u(const QString &pathOrUrl) {
    m_mpv->showOsdMessage("Loading Playlist...", 5000);

    if (QFile::exists(pathOrUrl)) {
        auto items = M3uParser::parseFile(pathOrUrl);
        if (items.isEmpty()) {
            m_mpv->loadFile(pathOrUrl);
            return;
        }
        QString albName = QFileInfo(pathOrUrl).completeBaseName();
        m_playlistF8->loadM3uPlaylist(items, albName);
        m_playlistF8->show();
        m_playlistF8->raise();
        m_mpv->showOsdMessage(QString("Loaded %1 channels from playlist").arg(items.size()), 3500);
        playFile(items.first().url, items.first().title);
        return;
    }

    if (pathOrUrl.startsWith("http://", Qt::CaseInsensitive) || pathOrUrl.startsWith("https://", Qt::CaseInsensitive)) {
        auto *nam = new QNetworkAccessManager(this);
        nam->setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
        QNetworkRequest req{QUrl(pathOrUrl)};
        req.setRawHeader("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36 PetPlayer");
        req.setTransferTimeout(15000);

        QNetworkReply *reply = nam->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, nam, reply, pathOrUrl]() {
            reply->deleteLater();
            nam->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                m_mpv->showOsdMessage("Could not parse remote playlist, playing stream directly...", 3000);
                m_mpv->loadFile(pathOrUrl);
                return;
            }
            constexpr qint64 kMaxPlaylistBytes = 20 * 1024 * 1024;
            QByteArray data;
            while (!reply->atEnd()) {
                QByteArray chunk = reply->read(65536);
                if (chunk.isEmpty()) break;
                if (static_cast<qint64>(data.size()) + chunk.size() > kMaxPlaylistBytes) {
                    m_mpv->showOsdMessage("Remote playlist too large, playing stream directly...", 3000);
                    m_mpv->loadFile(pathOrUrl);
                    return;
                }
                data.append(chunk);
            }
            QString content = QString::fromUtf8(data);

            if (M3uParser::isHlsVideoStream(content)) {
                m_mpv->loadFile(pathOrUrl);
                return;
            }

            auto items = M3uParser::parse(content, pathOrUrl);
            if (items.isEmpty()) {
                m_mpv->loadFile(pathOrUrl);
                return;
            }

            QString albName = "IPTV Playlist";
            QUrl qurl(pathOrUrl);
            QString lastSeg = qurl.path().section('/', -1);
            if (!lastSeg.isEmpty()) {
                albName = lastSeg.section('.', 0, 0).toUpper();
            }

            m_playlistF8->loadM3uPlaylist(items, albName);
            m_playlistF8->show();
            m_playlistF8->raise();
            m_mpv->showOsdMessage(QString("Loaded %1 channels into Playlist (F8)").arg(items.size()), 3500);

            playFile(items.first().url, items.first().title);
        });
        return;
    }

    m_mpv->loadFile(pathOrUrl);
}

void MainWindow::copyCurrentFrameToClipboard() {
    QString tmpPath = QDir::temp().filePath(QString("petplayer_clip_%1.png").arg(QUuid::createUuid().toString(QUuid::Id128)));
    m_mpv->takeScreenshot(tmpPath);

    // Poll with lifetime context 'this', 100ms interval, up to 15 attempts (1.5s max)
    QTimer *pollTimer = new QTimer(this);
    pollTimer->setInterval(100);
    connect(pollTimer, &QTimer::timeout, this, [this, tmpPath, attempts = 0, pollTimer]() mutable {
        attempts++;
        if (QFileInfo::exists(tmpPath) && QFileInfo(tmpPath).size() > 0) {
            QImage img(tmpPath);
            if (!img.isNull()) {
                QGuiApplication::clipboard()->setImage(img);
                m_mpv->showOsdMessage("Frame Copied to Clipboard");
                QFile::remove(tmpPath);
                pollTimer->stop();
                pollTimer->deleteLater();
                return;
            }
        }
        if (attempts >= 15) {
            if (QFileInfo::exists(tmpPath)) QFile::remove(tmpPath);
            m_mpv->showOsdMessage("Failed to copy frame");
            pollTimer->stop();
            pollTimer->deleteLater();
        }
    });
    pollTimer->start();
}

void MainWindow::update3dState() {
    if (m_controlBar && m_mpv) {
        m_controlBar->set3dActive(m_mpv->is3dEnabled());
    }
}
