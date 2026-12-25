#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QList>
#include <QStringList>
#include <QPoint>
#include <QSize>
#include <optional>
#include <mpv/client.h>

struct TrackInfo {
    int id = 0;
    QString type; // "video", "audio", "sub"
    QString title;
    QString lang;
    QString codec;
    bool isDefault = false;
    bool isSelected = false;
    bool isForced = false;
    bool isExternal = false;
    int samplerate = 0;
    int channels = 0;
    int bitrate = 0;
    QString externalFilename;
};

struct Bookmark {
    double time = 0.0;
    QString title;
    QString filePath;
};

struct ChapterInfo {
    int index = 0;
    double time = 0.0;
    QString title;
};

class MpvController : public QObject {
    Q_OBJECT
public:
    enum class FinishAction {
        Stop,
        RepeatFile,
        RepeatPlaylist,
        PlayNext,
        Quit,
        Shutdown
    };

    explicit MpvController(intptr_t wid = 0, QObject *parent = nullptr);
    ~MpvController() override;

    void shutdown();
    bool isShutDown() const { return m_mpv == nullptr; }
    bool didShutdownTimeOut() const { return m_shutdownTimedOut; }

    void setWindowId(intptr_t wid);
    void loadFile(const QString &pathOrUrl);
    void play();
    void pause();
    void togglePause();
    void stop();
    void seek(double seconds, bool relative = false);
    bool isPlaybackFinished() const { return m_finishEmitted; }
    void resetPlaybackFinished() { m_finishEmitted = false; }
    void frameStep();
    void frameBackStep();

    void setSpeed(double speed);
    double getSpeed() const { return m_speed; }

    void setVolume(double volume);
    double getVolume() const { return m_volume; }
    void setMaxVolume(int maxVol);
    int getMaxVolume() const { return m_maxVolume; }
    void setMute(bool mute);
    void toggleMute();
    bool isMuted() const { return m_muted; }

    void setAbA();
    void setAbB();
    void clearAbRepeat(bool showOsd = true);
    void cycleAbRepeat();
    void resetAbA();
    void resetAbB();
    void shiftAbA(double delta);
    void shiftAbB(double delta);
    void shiftBothAb(double delta);
    void toggleAbRepeat();
    void autoRepeatSubtitleSection();
    void autoRepeatMarkerSection();

    // Audio Sync & Controls
    void setAudioDelay(double seconds);
    double getAudioDelay() const { return m_audioDelay; }
    void setEqualizerBands(const QList<double> &bands);
    void setEqualizerEnabled(bool enabled);
    void toggleEqualizer() { setEqualizerEnabled(!m_eqEnabled); }
    void setNormalizerEnabled(bool enabled);
    bool isNormalizerEnabled() const { return m_normEnabled; }
    void toggleNormalizer() { setNormalizerEnabled(!m_normEnabled); }
    void setCrossfeedEnabled(bool enabled);
    bool isCrossfeedEnabled() const { return m_crossfeedEnabled; }
    void toggleCrystality();
    void toggleNoiseReduction();
    void toggleReverb();
    void toggleVoiceRemoval();
    void toggleVoiceEmphasis();
    void toggleSwapStereo();
    void toggleAudioTransform();
    void adjustPitch(double delta);
    void resetPitch();
    void setAudioStretch(bool enabled);
    void setAudioDevice(const QString &device);
    void setAudioSpdif(bool enabled);
    bool isAudioSpdif() const { return m_audioSpdif; }
    void toggleAudioSpdif() { setAudioSpdif(!m_audioSpdif); }
    void setAudioPriority(const QString &priority);
    QString getAudioPriority() const { return m_audioPriority; }
    void applyEqualizerPreset(const QString &presetName);

    // Subtitles
    void setSubDelay(double seconds);
    double getSubDelay() const { return m_subDelay; }
    void setSubVisibility(bool visible);
    void toggleSubVisibility();
    bool isSubVisible() const { return m_subVisible; }
    void setSubFontSize(int size);
    void adjustSubFontSize(int delta);
    void setSubPos(int pos);
    int getSubPos() const { return m_subPos; }
    void adjustSubPos(int delta);
    void setSubtitleFont(const QString &fontFamily);
    void setSubtitleColor(const QString &hexColor);
    void setSubtitleBorderColor(const QString &hexColor);
    void setSubtitleAlignment(const QString &align);
    void setSubtitlePriority(const QString &priority);
    void loadExternalSub(const QString &subPath);
    void setSubBold(bool bold);
    void toggleSubBold();
    bool isSubBold() const { return m_subBold; }
    void stepSubtitle(int direction);
    void seekKeyframe(int direction);
    void reloadSubtitle();
    void saveSubtitleCopy();
    void setPropertyString(const char *name, const QString &value);

    // Tracks
    QList<TrackInfo> getTracks() const;
    void setAudioTrack(int id);
    void cycleAudioTrack();
    int getAudioTrack() const { return m_currentAudioTrack; }
    void setSubtitleTrack(int id, bool showOsd = true);
    void cycleSubtitleTrack();
    int getSubtitleTrack() const { return m_currentSubTrack; }
    void setSecondarySubtitleTrack(int id);
    void setVideoTrack(int id);
    void cycleVideoTrack();

    // Video Geometry & Enhancements
    void setColorControls(int brightness, int contrast, int saturation, int hue);
    void resetColorControls();
    void adjustBrightness(int delta);
    void adjustContrast(int delta);
    void adjustSaturation(int delta);
    void adjustHue(int delta);
    void toggleColorControls();

    void setRotation(int degrees);
    void cycleRotation();
    void setDeinterlace(const QString &mode);
    void cycleDeinterlace();
    void setAspectRatio(const QString &aspect);
    void cycleAspectRatio();

    void setFlipHorizontal(bool flip);
    bool isFlipHorizontal() const { return m_hflip; }
    void toggleFlipHorizontal();
    void setFlipVertical(bool flip);
    bool isFlipVertical() const { return m_vflip; }
    void toggleFlipVertical();
    void setDeband(bool enabled);
    bool isDeband() const { return m_deband; }
    void toggleDeband();
    void setSharpen(bool enabled);
    bool isSharpen() const { return m_sharpen; }
    void toggleSharpen();

    void toggleSoften();
    void toggleLevelControl();
    void toggleDenoise();
    void toggleVideoTransform();

    void setHdrToneMapping(const QString &mode);
    void setScalingAlgorithm(const QString &scale);
    void setHwDec(const QString &hwdec);
    // 3D Video Mode
    void set3dEnabled(bool enabled);
    bool is3dEnabled() const { return m_3dEnabled; }
    void toggle3d();
    void set3dInputFormat(const QString &inFmt);
    QString get3dInputFormat() const { return m_3dIn; }
    void set3dOutputFormat(const QString &outFmt);
    QString get3dOutputFormat() const { return m_3dOut; }
    void set3dSwap(bool swap);
    bool is3dSwap() const { return m_3dSwap; }
    void toggle3dSwap() { set3dSwap(!m_3dSwap); }
    void set3dPreset(const QString &inFmt, const QString &outFmt);
    void set3dMode(const QString &mode);
    void cycle3dMode();
    QString get3dMode() const;
    static QString get3dInLabel(const QString &fmt);
    static QString get3dOutLabel(const QString &fmt);

    void set360Vr(bool enabled);
    bool is360Vr() const { return m_360vr; }
    void toggle360Vr() { set360Vr(!m_360vr); }
    void adjustVrView(double deltaYaw, double deltaPitch);
    void adjustVrFov(double deltaFov);
    void clearWatchLater();
    void setPanAndScan(double val);

    // Pan & Zoom
    void adjustZoom(double delta);
    void adjustPan(double dx, double dy);
    void adjustScale(double sx, double sy);
    void resetPanZoom();
    void cycleFrameSizePreset();
    void cycleFinishAction();

    // Bookmarks & Chapters
    void addBookmark(const QString &title = QString());
    void removeBookmark(int index);
    void seekBookmark(int index);
    const QList<Bookmark>& getBookmarks() const { return m_bookmarks; }
    QList<Bookmark> getBookmarksForCurrentFile() const;
    QList<Bookmark> getBookmarksForFile(const QString &filePath) const;
    void loadBookmarks();
    void saveBookmarks();
    void exportBookmarksPbf(const QString &pbfPath);
    void importBookmarksPbf(const QString &pbfPath);
    QList<ChapterInfo> getChapters() const;
    void nextChapter();
    void prevChapter();
    void seekChapter(int index);

    // Playback Rules
    void setSkipIntroSeconds(int seconds) { m_skipIntro = seconds; }
    int getSkipIntroSeconds() const { return m_skipIntro; }
    void setSkipOutroSeconds(int seconds) { m_skipOutro = seconds; }
    int getSkipOutroSeconds() const { return m_skipOutro; }
    void setFinishAction(FinishAction action) { m_finishAction = action; }
    FinishAction getFinishAction() const { return m_finishAction; }
    void setSeamlessPlayback(bool enabled);
    void setResumeEnabled(bool enabled);
    bool isResumeEnabled() const { return m_resumeEnabled; }
    void setPendingSeek(double seconds) { m_pendingSeek = seconds; }
    double getPendingSeek() const { return m_pendingSeek; }

    // Devices & Recording
    void openWebcam(const QString &device = "/dev/video0");
    void openScreenCapture();
    void openOpticalDisc(const QString &path);
    bool startRecording(const QString &outputPath, const QString &format = "mp4");
    void stopRecording();
    bool isRecording() const { return m_isRecording; }
    QString getRecordOutput() const { return m_recordOutput; }
    QString getRecordFormat() const { return m_recordFormat; }
    void burstCapture(int count = 10, int intervalMs = 200, const QString &dir = QString());

    // OSD & Screenshot
    void showOsdMessage(const QString &text, int durationMs = 2500);
    void toggleTabInfo();
    void takeScreenshot(const QString &outputPath);

    double getCurrentTime() const { return m_currentTime; }
    double getDuration() const { return m_duration; }
    QString getCurrentFile() const { return m_currentFile; }

    QString getPropertyString(const QString &prop) const;
    double getPropertyDouble(const QString &prop) const;
    int64_t getPropertyInt(const QString &prop) const;

    bool isHardwareDecoding() const { return !m_hwdecCurrent.isEmpty() && m_hwdecCurrent != "no"; }
    void toggleHwDec();
    QString getVideoCodec() const { return m_videoFormat; }
    QString getAudioCodec() const { return m_audioFormat; }
    QString getHwDecCurrent() const { return m_hwdecCurrent; }
    int getVideoWidth() const { return m_videoWidth; }
    int getVideoHeight() const { return m_videoHeight; }
    QSize getVideoSize() const { return QSize(m_videoWidth, m_videoHeight); }

signals:
    void timeChanged(double seconds);
    void durationChanged(double seconds);
    void playStateChanged(bool isPlaying);
    void volumeChanged(double volume);
    void muteChanged(bool isMuted);
    void speedChanged(double speed);
    void titleChanged(const QString &title);
    void abRepeatUpdated(double a, double b, bool hasA, bool hasB);
    void tracksChanged();
    void chaptersChanged();
    void bookmarksChanged();
    void cacheChanged(double ratio);
    void playbackFinished();
    void mediaPropertiesChanged();
    void videoDimensionsChanged(int width, int height);
    void loadFailed(const QString &file, const QString &reason);
    void recordingStateChanged(bool isRecording);
    void colorControlsChanged(int brightness, int contrast, int saturation, int hue);
    void subFontSizeChanged(int size);
    void subPosChanged(int pos);
    void subDelayChanged(double seconds);

private slots:
    void processMpvEvents();

private:
    void finalizeRecording(const QString &outTarget, const QString &tempFile, const QString &fmt, bool allowTranscode);
    void initMpv(intptr_t wid);
    void updateAudioFilters();
    void updateVideoFilters();
    void checkAbRepeat(double time);
    void checkSkipIntervals(double time);

    mpv_handle *m_mpv = nullptr;
    QTimer *m_eventTimer = nullptr;
    intptr_t m_wid = 0;
    bool m_shutdownTimedOut = false;

    QString m_hwdecCurrent;
    QString m_hwdecConfig = "auto-safe";
    QString m_videoFormat;
    QString m_audioFormat;
    int m_videoWidth = 0;
    int m_videoHeight = 0;

    double m_currentTime = 0.0;
    double m_duration = 0.0;
    bool m_isPaused = false;
    double m_volume = 100.0;
    int m_maxVolume = 200;
    bool m_muted = false;
    double m_speed = 1.0;
    double m_audioDelay = 0.0;
    double m_subDelay = 0.0;
    QString m_currentFile;

    std::optional<double> m_abA;
    std::optional<double> m_abB;
    bool m_abSeeking = false;
    bool m_skipIntroTriggered = false;
    bool m_skipOutroTriggered = false;
    bool m_finishEmitted = false;

    // Filters & Enhancements state
    QList<double> m_eqBands;
    bool m_eqEnabled = false;
    bool m_normEnabled = false;
    bool m_crossfeedEnabled = false;
    bool m_audioStretch = true;
    bool m_audioSpdif = false;
    QString m_audioPriority = "eng,kor,jpn,chi,spa";

    bool m_hflip = false;
    bool m_vflip = false;
    bool m_deband = false;
    bool m_sharpen = false;
    bool m_360vr = false;
    bool m_3dEnabled = false;
    QString m_3dIn = "sbs2l";
    QString m_3dOut = "arcd";
    bool m_3dSwap = false;
    QString m_3dMode = "off";

    int m_currentAudioTrack = 1;
    int m_currentSubTrack = 1;

    QList<Bookmark> m_bookmarks;
    int m_skipIntro = 0;
    int m_skipOutro = 0;
    FinishAction m_finishAction = FinishAction::PlayNext;

    bool m_resumeEnabled = true;
    double m_pendingSeek = -1.0;
    bool m_isRecording = false;
    QString m_recordOutput;
    QString m_recordFormat;
    QString m_recordTempFile;

    bool m_subVisible = true;
    bool m_subBold = false;
    int m_subFontSize = 45;
    int m_subPos = 100;
    int m_rotation = 0;
    int m_aspectRatioIdx = 0;
    int m_brightness = 0;
    int m_contrast = 0;
    int m_saturation = 0;
    int m_hue = 0;
    int m_savedBrightness = 0;
    int m_savedContrast = 0;
    int m_savedSaturation = 0;
    int m_savedHue = 0;
    bool m_colorEnabled = true;

    double m_videoZoom = 0.0;
    double m_videoPanX = 0.0;
    double m_videoPanY = 0.0;
    double m_videoScaleX = 1.0;
    double m_videoScaleY = 1.0;

    bool m_crystality = false;
    bool m_noiseReduction = false;
    bool m_reverb = false;
    bool m_voiceRemoval = false;
    bool m_voiceEmphasis = false;
    bool m_swapStereo = false;
    bool m_audioTransform = false;
    double m_audioPitch = 1.0;

    bool m_soften = false;
    bool m_levelControl = false;
    bool m_denoise = false;
    bool m_videoTransform = false;
    double m_vrYaw = 0.0;
    double m_vrPitch = 0.0;
    double m_vrFov = 100.0;
};
