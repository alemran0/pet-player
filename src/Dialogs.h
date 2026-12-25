#pragma once

#include <QDialog>
#include <QLineEdit>
#include <QSpinBox>
#include <QComboBox>
#include <QTableWidget>
#include <QPushButton>
#include <QLabel>
#include <QCheckBox>
#include <QTextEdit>
#include <QProgressBar>
#include <QProcess>

class MpvController;

class GoToTimeDialog : public QDialog {
    Q_OBJECT
public:
    GoToTimeDialog(double currentTime, double duration, QWidget *parent = nullptr);
signals:
    void timeEntered(double seconds);
private slots:
    void onJump();
private:
    double m_duration = 0.0;
    QSpinBox *m_spinH = nullptr;
    QSpinBox *m_spinM = nullptr;
    QSpinBox *m_spinS = nullptr;
};

class OpenUrlDialog : public QDialog {
    Q_OBJECT
public:
    explicit OpenUrlDialog(QWidget *parent = nullptr);
signals:
    void urlEntered(const QString &url);
private slots:
    void onOpen();
private:
    QLineEdit *m_editUrl = nullptr;
};

class CodecInfoDialog : public QDialog {
    Q_OBJECT
public:
    CodecInfoDialog(const QString &filePath, double duration, MpvController *mpv, QWidget *parent = nullptr);
};

class BookmarkDialog : public QDialog {
    Q_OBJECT
public:
    BookmarkDialog(MpvController *mpv, QWidget *parent = nullptr);
    void refreshTable();
private slots:
    void onAdd();
    void onDelete();
    void onJump();
    void onExport();
    void onImport();
private:
    MpvController *m_mpv = nullptr;
    QTableWidget *m_table = nullptr;
    QCheckBox *m_chkCurrentOnly = nullptr;
    QList<int> m_displayedIndices;
};

class SubtitleExplorerDialog : public QDialog {
    Q_OBJECT
public:
    SubtitleExplorerDialog(MpvController *mpv, QWidget *parent = nullptr);
private slots:
    void onSearchTextChanged(const QString &text);
    void onItemDoubleClicked(int row, int col);
    void onShiftSync();
    void onSaveSub();
private:
    void parseSubFile(const QString &path);
    MpvController *m_mpv = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    QTableWidget *m_table = nullptr;
    QString m_loadedPath;
    struct Cue { double start; double end; QString text; };
    QList<Cue> m_cues;
};

class QProgressBar;
class SubtitleFetcher;

class OpenSubtitlesDialog : public QDialog {
    Q_OBJECT
public:
    OpenSubtitlesDialog(MpvController *mpv, QWidget *parent = nullptr);
    ~OpenSubtitlesDialog() override;
private slots:
    void onSearch();
    void onScanLocal();
    void onDownload();
    void onTableDoubleClicked(int row, int col);
private:
    MpvController *m_mpv = nullptr;
    QLineEdit *m_queryEdit = nullptr;
    QComboBox *m_providerCombo = nullptr;
    QComboBox *m_langCombo = nullptr;
    QPushButton *m_btnSearch = nullptr;
    QPushButton *m_btnCancel = nullptr;
    QPushButton *m_scanLocalBtn = nullptr;
    QPushButton *m_btnDownload = nullptr;
    QTableWidget *m_table = nullptr;
    QLabel *m_statusLabel = nullptr;
    QProgressBar *m_progress = nullptr;
    SubtitleFetcher *m_fetcher = nullptr;
    uint64_t m_searchRunId = 0;
    uint64_t m_downloadRunId = 0;
};

class WhisperSubtitlesDialog : public QDialog {
    Q_OBJECT
public:
    WhisperSubtitlesDialog(MpvController *mpv, QWidget *parent = nullptr);
    ~WhisperSubtitlesDialog() override;
private slots:
    void onStartTranscribe();
private:
    void checkWhisperAvailable();
    MpvController *m_mpv = nullptr;
    QComboBox *m_modelCombo = nullptr;
    QComboBox *m_langCombo = nullptr;
    QPushButton *m_startBtn = nullptr;
    QPushButton *m_cancelBtn = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel *m_statusLabel = nullptr;
    QProcess *m_activeProc = nullptr;
    bool m_cancelled = false;
    bool m_whisperAvailable = false;
};

class VideoRecordDialog : public QDialog {
    Q_OBJECT
public:
    VideoRecordDialog(MpvController *mpv, QWidget *parent = nullptr);
    void refreshOutputPath();

protected:
    void keyPressEvent(QKeyEvent *event) override;

private slots:
    void onToggleRecord();
    void updateUiState();
private:
    MpvController *m_mpv = nullptr;
    QLineEdit *m_pathEdit = nullptr;
    QComboBox *m_formatCombo = nullptr;
    QPushButton *m_recordBtn = nullptr;
};

class ThumbnailSheetDialog : public QDialog {
    Q_OBJECT
public:
    ThumbnailSheetDialog(MpvController *mpv, QWidget *parent = nullptr);
    ~ThumbnailSheetDialog() override;
private slots:
    void onGenerate();
private:
    MpvController *m_mpv = nullptr;
    QComboBox *m_gridCombo = nullptr;
    QLineEdit *m_outDirEdit = nullptr;
    QPushButton *m_genBtn = nullptr;
    QPushButton *m_cancelBtn = nullptr;
    QProgressBar *m_progress = nullptr;
    QProcess *m_activeProc = nullptr;
    bool m_cancelled = false;
};

class SleepTimerDialog : public QDialog {
    Q_OBJECT
public:
    SleepTimerDialog(bool isTimerActive, int remainingMinutes, QWidget *parent = nullptr);
signals:
    void sleepActionTriggered(int actionType, int minutes);
    void cancelTimerRequested();
private slots:
    void onStart();
    void onCancelTimer();
private:
    QComboBox *m_actionCombo = nullptr;
    QSpinBox *m_minutesSpin = nullptr;
    QPushButton *m_btnCancelTimer = nullptr;
    QLabel *m_statusLabel = nullptr;
};

class ShutdownCountdownDialog : public QDialog {
    Q_OBJECT
public:
    ShutdownCountdownDialog(int actionType, int timeoutSeconds = 30, QWidget *parent = nullptr);
signals:
    void countdownExpired();
    void countdownAborted();
protected:
    void keyPressEvent(QKeyEvent *event) override;
private slots:
    void onTick();
private:
    int m_remainingSeconds = 30;
    int m_actionType = 0;
    QLabel *m_msgLabel = nullptr;
    QLabel *m_timerLabel = nullptr;
    QProgressBar *m_progress = nullptr;
    QTimer *m_timer = nullptr;
};

class CaptureDeviceDialog : public QDialog {
    Q_OBJECT
public:
    CaptureDeviceDialog(QWidget *parent = nullptr);
signals:
    void deviceSelected(const QString &source);
private slots:
    void onOpen();
private:
    QComboBox *m_sourceCombo = nullptr;
    QLineEdit *m_deviceEdit = nullptr;
};
