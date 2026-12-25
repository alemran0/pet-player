#pragma once

#include <QDialog>
#include <QListWidget>
#include <QStackedWidget>
#include <QLineEdit>
#include <QCheckBox>
#include <QSpinBox>
#include <QComboBox>
#include <QFontComboBox>
#include <QTableWidget>
#include <QSettings>

class PreferencesDialogF5 : public QDialog {
    Q_OBJECT
public:
    explicit PreferencesDialogF5(QWidget *parent = nullptr);

    void loadSettings();
    void saveSettings();

signals:
    void settingChanged(const QString &key, const QVariant &value);
    void settingsApplied();

private slots:
    void onSearchTextChanged(const QString &text);
    void onApplyClicked();
    void onOkClicked();

private:
    void setupUi();
    void buildGeneralPage();
    void buildPlaybackPage();
    void buildVideoPage();
    void buildAudioPage();
    void buildSubtitlesPage();
    void buildKeyboardPage();
    void buildMousePage();
    void buildCapturePage();

    QLineEdit *m_searchEdit = nullptr;
    QListWidget *m_navList = nullptr;
    QStackedWidget *m_pages = nullptr;

    // General
    QCheckBox *m_chkResume = nullptr;
    QCheckBox *m_chkRememberSize = nullptr;
    QCheckBox *m_chkPauseOnMinimize = nullptr;
    QCheckBox *m_chkAlwaysOnTop = nullptr;
    QComboBox *m_comboOpenFileBehavior = nullptr;
    QComboBox *m_comboLanguage = nullptr;

    // Playback
    QSpinBox *m_spinSeekStep = nullptr;
    QSpinBox *m_spinSkipIntro = nullptr;
    QSpinBox *m_spinSkipOutro = nullptr;
    QComboBox *m_comboFinishAction = nullptr;
    QCheckBox *m_chkAutoPlayFolder = nullptr;
    QComboBox *m_comboFolderSort = nullptr;
    QCheckBox *m_chkFolderLoop = nullptr;
    QComboBox *m_comboWindowSize = nullptr;
    QCheckBox *m_chkHoverPreview = nullptr;
    QCheckBox *m_chkSeamless = nullptr;

    // Video
    QComboBox *m_comboHwdec = nullptr;
    QComboBox *m_comboHdr = nullptr;
    QComboBox *m_comboScaler = nullptr;
    QComboBox *m_comboDeinterlace = nullptr;
    QCheckBox *m_chkDeband = nullptr;
    QCheckBox *m_chkSharpen = nullptr;

    // Audio
    QComboBox *m_comboAudioDevice = nullptr;
    QSpinBox *m_spinMaxVolume = nullptr;
    QLineEdit *m_editAudioPriority = nullptr;
    QCheckBox *m_chkNorm = nullptr;
    QCheckBox *m_chkCrossfeed = nullptr;
    QCheckBox *m_chkSpdif = nullptr;

    // Subtitles
    QFontComboBox *m_comboFont = nullptr;
    QSpinBox *m_spinFontSize = nullptr;
    QSpinBox *m_spinSubPos = nullptr;
    QPushButton *m_btnSubColor = nullptr;
    QString m_subColorHex = "#FFFF00";
    void updateSubColorButton();
    QLineEdit *m_editSubPriority = nullptr;
    QLineEdit *m_editSubdlApiKey = nullptr;
    QLineEdit *m_editWyzieApiKey = nullptr;

    // Keyboard
    QTableWidget *m_tableShortcuts = nullptr;

    // Mouse
    QComboBox *m_comboLeftClick = nullptr;
    QComboBox *m_comboLeftDblClick = nullptr;
    QComboBox *m_comboWheel = nullptr;

    // Capture
    QComboBox *m_comboShotFormat = nullptr;
    QLineEdit *m_editShotDir = nullptr;
};
