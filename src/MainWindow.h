#pragma once

#include <QWidget>
#include <QRect>
#include <QPoint>
#include <QTimer>
#include <QDateTime>

class MpvController;
class TitleBar;
class VideoWidget;
class SeekBar;
class ControlBar;
class ControlPanelF7;
class PlaylistWindowF8;
class PreferencesDialogF5;
class ContextMenu;
class VideoRecordDialog;
class BookmarkDialog;

class MainWindow : public QWidget {
    Q_OBJECT
public:
    explicit MainWindow(const QString &initialFile = QString(), QWidget *parent = nullptr);
    ~MainWindow() override;

    MpvController* getMpv() { return m_mpv; }

public slots:
    void playFile(const QString &pathOrUrl, const QString &title = QString());
    void playNext();
    void playPrev();
    void toggleFullscreen();
    void toggleBorderless();
    void toggleControlPanel();
    void togglePlaylist();
    void openPreferences();
    void openFileDialog();
    void openFolderDialog();
    void openUrlDialog();
    void openGotoTimeDialog();
    void openCodecInfoDialog();
    void takeScreenshot();

    // New dialogs & features
    void openBookmarkDialog();
    void openSubtitleExplorerDialog();
    void openOnlineSubtitlesDialog();
    void openWhisperDialog();
    void openVideoRecordDialog();
    void openThumbnailSheetDialog();
    void openSleepTimerDialog();
    bool isSleepTimerActive() const;
    int getSleepTimerRemainingMinutes() const;
    void cancelSleepTimer();
    void openCaptureDeviceDialog();
    void copyCurrentTimeToClipboard();
    void openFromClipboard();
    void setWindowPreset(double scale);
    void showStreamSelectorMenu();

    void seekDelta(double seconds);
    void adjustVolume(int delta);
    void speedUp();
    void speedDown();
    void setSpeed(double speed);
    void adjustSubDelay(double delta);
    void adjustAudioDelay(double delta);
    void showContextMenu(const QPoint &globalPos = QPoint());

    void exitFullscreen();
    void toggleFullscreenKeepAspect();
    void toggleFullscreenStretch();
    void toggleFullscreenCustom();
    void toggleFullscreenNextScreen();
    void copyCurrentFrameToClipboard();
    void moveWindowPreset(int cornerOrSide);
    void adjustWindowScale(double factor);
    void applyPreferences();
    void setAlwaysOnTop(bool enable);
    bool isAlwaysOnTop() const { return m_isAlwaysOnTop; }
    void update3dState();

protected:
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *obj, QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onTimeChanged(double seconds);
    void onDurationChanged(double seconds);
    void onVolumeChanged(double volume);
    void onMuteChanged(bool muted);
    void onSpeedChanged(double speed);
    void onTitleChanged(const QString &title);
    void onPlaybackFinished();
    void onUserActivity();
    void hideControlsInFullscreen();
    void onSleepTimerAction(int actionType, int minutes);
    void onVideoDimensionsChanged(int width, int height);
    void onVideoSingleClicked();
    void onVideoDoubleClicked();
    void onVideoWheel(int delta);
    void onLoadFailed(const QString &file, const QString &reason);

private:
    void setupUi();
    void updateLayout();
    void setupShortcuts();
    void resizeTo480p();
    void applyPendingVideoDimensions();
    void installRecursiveEventFilter(QWidget *w);
    void handleFullscreenHover(const QPoint &globalPt);
    void startShutdownCountdown(int actionType);
    int calcResizeEdge(const QPoint &globalPt);
    void updateCursorForEdge(int edge, QWidget *sourceWidget = nullptr);
    void performResize(const QPoint &globalPt);

    TitleBar *m_titleBar = nullptr;
    VideoWidget *m_videoWidget = nullptr;
    class IdlePlaceholder *m_idlePlaceholder = nullptr;
    QWidget *m_bottomBar = nullptr;
    SeekBar *m_seekBar = nullptr;
    ControlBar *m_controlBar = nullptr;

    MpvController *m_mpv = nullptr;
    ControlPanelF7 *m_panelF7 = nullptr;
    PlaylistWindowF8 *m_playlistF8 = nullptr;
    PreferencesDialogF5 *m_prefF5 = nullptr;
    VideoRecordDialog *m_recordDlg = nullptr;
    BookmarkDialog *m_bookmarkDlg = nullptr;
    ContextMenu *m_contextMenu = nullptr;

    bool m_isAlwaysOnTop = false;

    bool m_isFullscreen = false;
    bool m_isBorderless = true;
    bool m_isBorderlessFullscreen = false;
    QRect m_prevGeom;
    int m_resizeEdge = 0;
    bool m_resizing = false;
    bool m_draggingWindow = false;
    bool m_cursorIsResize = false;
    QPoint m_dragStartPos;
    QRect m_dragStartGeom;
    double m_seekStep = 5.0;

    QTimer *m_autohideTimer = nullptr;
    QTimer *m_sleepTimer = nullptr;
    QTimer *m_dimTimer = nullptr;
    int m_pendingVideoWidth = 0;
    int m_pendingVideoHeight = 0;
    int m_sleepAction = 0;
    QDateTime m_sleepTimerTarget;

    bool m_pauseOnMinimize = false;
    bool m_wasPlayingBeforeMinimize = false;
    bool m_addFolderFiles = false;
    bool m_autoPlayNextFolderVideo = true;
    int m_folderSortMode = 0;
    bool m_folderLoop = false;
    int m_defaultWindowSize = 0;
    bool m_isPlaying = false;
    int m_mouseLeftClick = 0;
    int m_mouseLeftDblClick = 0;
    int m_mouseWheel = 0;

    bool isM3uPathOrUrl(const QString &pathOrUrl);
    void loadAndPlayM3u(const QString &pathOrUrl);
    QString findSiblingFolderVideo(const QString &currentPath, int offset, bool allowWrap) const;

    QString m_currentMediaTitle;
    QString m_lastFinishedFile;
    QString m_lastFinishedTitle;
    bool m_closing = false;
    int m_consecutiveLoadFailures = 0;
};
