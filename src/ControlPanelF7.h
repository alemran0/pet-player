#pragma once

#include <QWidget>
#include <QTabWidget>
#include <QSlider>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QLabel>
#include <QList>

class ControlPanelF7 : public QWidget {
    Q_OBJECT
public:
    explicit ControlPanelF7(QWidget *parent = nullptr);
    void reloadSettings();

    void syncSpeed(double speed);
    void syncColorControls(int b, int c, int s, int h);
    void syncSubFontSize(int size);
    void syncSubPos(int pos);
    void syncSubDelay(double delay);

signals:
    void colorChanged(int b, int c, int s, int h);
    void videoResetRequested();
    void deinterlaceToggled(bool enabled);
    void flipHToggled(bool enabled);
    void flipVToggled(bool enabled);
    void debandToggled(bool enabled);
    void sharpenToggled(bool enabled);

    void eqBandsChanged(const QList<double> &bands);
    void eqToggled(bool enabled);
    void normalizerToggled(bool enabled);
    void crossfeedToggled(bool enabled);

    void subDelayChanged(double seconds);
    void subFontSizeChanged(int size);
    void subPosChanged(int pos);
    void subAlignChanged(const QString &align);

    void speedChanged(double speed);
    void abAClicked();
    void abBClicked();
    void abClearClicked();
    void skipIntroChanged(int seconds);
    void skipOutroChanged(int seconds);

protected:
    void keyPressEvent(QKeyEvent *event) override;

private slots:
    void onColorSliderChanged();
    void onEqSliderChanged();
    void onPresetSelected(const QString &name);
    void onSpeedSliderChanged(int val);

private:
    void setupVideoTab();
    void setupAudioTab();
    void setupSubtitleTab();
    void setupPlaybackTab();

    QTabWidget *m_tabs = nullptr;

    // Video
    QSlider *m_sliderBright = nullptr;
    QSlider *m_sliderContrast = nullptr;
    QSlider *m_sliderSat = nullptr;
    QSlider *m_sliderHue = nullptr;
    QCheckBox *m_chkDeinterlace = nullptr;
    QCheckBox *m_chkFlipH = nullptr;
    QCheckBox *m_chkFlipV = nullptr;
    QCheckBox *m_chkDeband = nullptr;
    QCheckBox *m_chkSharpen = nullptr;

    // Audio
    QCheckBox *m_chkEq = nullptr;
    QComboBox *m_comboPresets = nullptr;
    QList<QSlider*> m_eqSliders;
    QCheckBox *m_chkNorm = nullptr;
    QCheckBox *m_chkCrossfeed = nullptr;

    // Subtitles
    QDoubleSpinBox *m_spinSubDelay = nullptr;
    QSlider *m_sliderSubFont = nullptr;
    QSlider *m_sliderSubPos = nullptr;
    QComboBox *m_comboSubAlign = nullptr;

    // Playback
    QLabel *m_lblSpeed = nullptr;
    QSlider *m_sliderSpeed = nullptr;
    QSpinBox *m_spinSkipIntro = nullptr;
    QSpinBox *m_spinSkipOutro = nullptr;
};
