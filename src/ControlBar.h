#pragma once

#include <QFrame>
#include <QPushButton>
#include <QLabel>
#include <QSlider>

class ControlBar : public QFrame {
    Q_OBJECT
public:
    explicit ControlBar(QWidget *parent = nullptr);

    void setPlayingState(bool isPlaying);
    void setTime(double currentTime, double duration);
    void setVolume(double volume);
    void setMaxVolume(int maxVol);
    void setMuted(bool muted);
    void setHwDecState(bool isHw);
    void setVideoCodec(const QString &codec);
    void setAudioCodec(const QString &codec);
    void set360Active(bool active);
    void set3dActive(bool active);
    QPushButton* streamButton() const { return m_btnStream; }

signals:
    void playPauseClicked();
    void stopClicked();
    void prevClicked();
    void nextClicked();
    void skipRequested(double seconds);
    void openClicked();
    void volumeChanged(double volume);
    void muteToggled();
    void hwDecClicked();
    void vr360Clicked();
    void stereo3dClicked();
    void stereo3dMenuRequested(const QPoint &pos);
    void subtitlesClicked();
    void preferencesClicked();
    void streamSelectorClicked();
    void abRepeatClicked();
    void controlPanelToggled();
    void playlistToggled();
    void fullscreenToggled();

protected:
    void wheelEvent(QWheelEvent *event) override;
    bool eventFilter(QObject *obj, QEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    void updateTimeLabel();
    void updateVolumeIcon(bool muted);

    QPoint m_dragPos;
    QPoint m_pressPos;
    bool m_isDragging = false;

    QPushButton *m_btnPlay = nullptr;
    QPushButton *m_btnStop = nullptr;
    QPushButton *m_btnPrev = nullptr;
    QPushButton *m_btnNext = nullptr;
    QPushButton *m_btnOpen = nullptr;
    QLabel *m_lblTime = nullptr;

    QPushButton *m_badgeHw = nullptr;
    QLabel *m_badgeVideo = nullptr;
    QLabel *m_badgeAudio = nullptr;

    QPushButton *m_btnVolume = nullptr;
    QSlider *m_sliderVolume = nullptr;
    QPushButton *m_btn360 = nullptr;
    QPushButton *m_btn3D = nullptr;
    QPushButton *m_btnSub = nullptr;
    QPushButton *m_btnStream = nullptr;
    QPushButton *m_btnCp = nullptr;
    QPushButton *m_btnPlaylist = nullptr;
    QPushButton *m_btnFs = nullptr;

    double m_currentTime = 0.0;
    double m_duration = 0.0;
    bool m_showRemaining = false;
    bool m_isMuted = false;
    int m_maxVolume = 200;
};

