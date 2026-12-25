#include "PreferencesDialogF5.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QGroupBox>
#include <QPushButton>
#include <QHeaderView>
#include <QStandardPaths>
#include <QColorDialog>

PreferencesDialogF5::PreferencesDialogF5(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Preferences - Pet Player (F5)");
    resize(700, 520);
    setObjectName("PreferencesDialogF5");

    setupUi();
    loadSettings();
}

void PreferencesDialogF5::setupUi() {
    auto *mainLayout = new QVBoxLayout(this);

    // Search Box
    auto *searchLayout = new QHBoxLayout();
    searchLayout->addWidget(new QLabel("Search Settings:", this));
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText("Type to filter categories and preferences...");
    searchLayout->addWidget(m_searchEdit);
    mainLayout->addLayout(searchLayout);

    auto *contentLayout = new QHBoxLayout();

    m_navList = new QListWidget(this);
    m_navList->setFixedWidth(160);
    m_navList->addItems({"General", "Playback", "Video", "Audio", "Subtitles", "Keyboard", "Mouse", "Capture & Tools"});
    contentLayout->addWidget(m_navList);

    m_pages = new QStackedWidget(this);
    contentLayout->addWidget(m_pages, 1);

    buildGeneralPage();
    buildPlaybackPage();
    buildVideoPage();
    buildAudioPage();
    buildSubtitlesPage();
    buildKeyboardPage();
    buildMousePage();
    buildCapturePage();

    mainLayout->addLayout(contentLayout);

    auto *btnLayout = new QHBoxLayout();
    btnLayout->addStretch(1);

    auto *btnOk = new QPushButton("OK", this);
    connect(btnOk, &QPushButton::clicked, this, &PreferencesDialogF5::onOkClicked);
    btnLayout->addWidget(btnOk);

    auto *btnCancel = new QPushButton("Cancel", this);
    connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
    btnLayout->addWidget(btnCancel);

    auto *btnApply = new QPushButton("Apply", this);
    connect(btnApply, &QPushButton::clicked, this, &PreferencesDialogF5::onApplyClicked);
    btnLayout->addWidget(btnApply);

    mainLayout->addLayout(btnLayout);

    connect(m_navList, &QListWidget::currentRowChanged, [this](int row){
        m_pages->setCurrentIndex(row);
    });
    connect(m_searchEdit, &QLineEdit::textChanged, this, &PreferencesDialogF5::onSearchTextChanged);

    m_navList->setCurrentRow(0);
}

void PreferencesDialogF5::onSearchTextChanged(const QString &text) {
    QString q = text.trimmed().toLower();
    int firstVisible = -1;

    for (int i = 0; i < m_navList->count(); ++i) {
        auto *item = m_navList->item(i);
        bool catMatch = q.isEmpty() || item->text().toLower().contains(q);
        bool anySettingMatch = false;

        if (i < m_pages->count()) {
            QWidget *page = m_pages->widget(i);
            const auto groupBoxes = page->findChildren<QGroupBox*>();

            for (auto *gb : groupBoxes) {
                bool gbMatch = q.isEmpty() || gb->title().toLower().contains(q);
                bool childMatch = false;

                const auto children = gb->findChildren<QWidget*>();
                for (auto *w : children) {
                    if (qobject_cast<QGroupBox*>(w)) continue;
                    QString title;
                    if (auto *cb = qobject_cast<QCheckBox*>(w)) title = cb->text();
                    else if (auto *lbl = qobject_cast<QLabel*>(w)) title = lbl->text();
                    else if (auto *btn = qobject_cast<QPushButton*>(w)) title = btn->text();

                    bool wMatch = q.isEmpty() || catMatch || gbMatch || (!title.isEmpty() && title.toLower().contains(q));
                    w->setVisible(wMatch);
                    if (wMatch && !q.isEmpty()) childMatch = true;
                }

                bool showGb = q.isEmpty() || catMatch || gbMatch || childMatch;
                gb->setVisible(showGb);
                if (showGb && !q.isEmpty()) anySettingMatch = true;
            }
        }

        bool match = catMatch || anySettingMatch;
        item->setHidden(!match);
        if (match && firstVisible == -1) {
            firstVisible = i;
        }
    }
    if (firstVisible != -1) {
        int cur = m_navList->currentRow();
        if (cur < 0 || m_navList->item(cur)->isHidden()) {
            m_navList->setCurrentRow(firstVisible);
        }
    }
}

void PreferencesDialogF5::buildGeneralPage() {
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);

    auto *grp = new QGroupBox("General Options", page);
    auto *gLay = new QVBoxLayout(grp);
    m_chkResume = new QCheckBox("Remember playback position per file (Resume playback)", grp);
    m_chkResume->setChecked(true);
    gLay->addWidget(m_chkResume);

    m_chkRememberSize = new QCheckBox("Remember window position and size on exit", grp);
    m_chkRememberSize->setChecked(true);
    gLay->addWidget(m_chkRememberSize);

    m_chkPauseOnMinimize = new QCheckBox("Pause playback when minimized", grp);
    gLay->addWidget(m_chkPauseOnMinimize);

    m_chkAlwaysOnTop = new QCheckBox("Always on top (Pin player above other windows)", grp);
    gLay->addWidget(m_chkAlwaysOnTop);

    auto *openLay = new QHBoxLayout();
    openLay->addWidget(new QLabel("When Opening Media:"));
    m_comboOpenFileBehavior = new QComboBox(grp);
    m_comboOpenFileBehavior->addItem("Open selected file only", 0);
    m_comboOpenFileBehavior->addItem("Add all files in same folder to playlist", 1);
    openLay->addWidget(m_comboOpenFileBehavior);
    gLay->addLayout(openLay);

    auto *langLay = new QHBoxLayout();
    langLay->addWidget(new QLabel("Interface Language:"));
    m_comboLanguage = new QComboBox(grp);
    m_comboLanguage->addItem("English (Default)");
    langLay->addWidget(m_comboLanguage);
    m_comboLanguage->setEnabled(false);
    m_comboLanguage->setToolTip("System language is English.");
    gLay->addLayout(langLay);

    layout->addWidget(grp);
    layout->addStretch(1);
    m_pages->addWidget(page);
}

void PreferencesDialogF5::buildPlaybackPage() {
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);

    auto *grp = new QGroupBox("Playback && Seeking", page);
    auto *sLay = new QVBoxLayout(grp);

    auto *row1 = new QHBoxLayout();
    row1->addWidget(new QLabel("Arrow Key Seek Interval:"));
    m_spinSeekStep = new QSpinBox(grp);
    m_spinSeekStep->setRange(1, 60);
    m_spinSeekStep->setValue(5);
    m_spinSeekStep->setSuffix(" sec");
    row1->addWidget(m_spinSeekStep);
    sLay->addLayout(row1);

    auto *row2 = new QHBoxLayout();
    row2->addWidget(new QLabel("Skip Opening / Intro:"));
    m_spinSkipIntro = new QSpinBox(grp);
    m_spinSkipIntro->setRange(0, 300);
    m_spinSkipIntro->setValue(0);
    m_spinSkipIntro->setSuffix(" sec");
    row2->addWidget(m_spinSkipIntro);
    sLay->addLayout(row2);

    auto *row3 = new QHBoxLayout();
    row3->addWidget(new QLabel("Skip Ending / Credits:"));
    m_spinSkipOutro = new QSpinBox(grp);
    m_spinSkipOutro->setRange(0, 300);
    m_spinSkipOutro->setValue(0);
    m_spinSkipOutro->setSuffix(" sec");
    row3->addWidget(m_spinSkipOutro);
    sLay->addLayout(row3);

    auto *row4 = new QHBoxLayout();
    row4->addWidget(new QLabel("When Playback Finishes:"));
    m_comboFinishAction = new QComboBox(grp);
    m_comboFinishAction->addItems({"Play Next Item in Playlist", "Repeat Current File", "Repeat Playlist", "Stop Playback", "Exit Pet Player"});
    row4->addWidget(m_comboFinishAction);
    sLay->addLayout(row4);

    m_chkAutoPlayFolder = new QCheckBox("Auto-play next video in same folder when finished", grp);
    m_chkAutoPlayFolder->setChecked(true);
    sLay->addWidget(m_chkAutoPlayFolder);

    auto *folderSortRow = new QHBoxLayout();
    folderSortRow->addWidget(new QLabel("Folder Auto-Play Order:"));
    m_comboFolderSort = new QComboBox(grp);
    m_comboFolderSort->addItem("Name (Natural: 1, 2, 10)", 0);
    m_comboFolderSort->addItem("Name (Reverse: Z–A)", 1);
    m_comboFolderSort->addItem("Date Modified (Oldest first)", 2);
    m_comboFolderSort->addItem("Date Modified (Newest first)", 3);
    m_comboFolderSort->addItem("File Size (Smallest first)", 4);
    m_comboFolderSort->addItem("File Size (Largest first)", 5);
    folderSortRow->addWidget(m_comboFolderSort);
    sLay->addLayout(folderSortRow);

    m_chkFolderLoop = new QCheckBox("Loop back to first video at end of folder", grp);
    m_chkFolderLoop->setChecked(false);
    sLay->addWidget(m_chkFolderLoop);

    connect(m_chkAutoPlayFolder, &QCheckBox::toggled, m_comboFolderSort, &QWidget::setEnabled);
    connect(m_chkAutoPlayFolder, &QCheckBox::toggled, m_chkFolderLoop, &QWidget::setEnabled);

    auto *row5 = new QHBoxLayout();
    row5->addWidget(new QLabel("Default Window Size:"));
    m_comboWindowSize = new QComboBox(grp);
    m_comboWindowSize->addItem("Do not resize (Keep current window size)", 0);
    m_comboWindowSize->addItem("Video original size (1.0x)", 1);
    m_comboWindowSize->addItem("1.5x video size", 2);
    m_comboWindowSize->addItem("2.0x video size", 3);
    m_comboWindowSize->addItem("Fit to screen", 4);
    row5->addWidget(m_comboWindowSize);
    sLay->addLayout(row5);

    m_chkHoverPreview = new QCheckBox("Show thumbnail preview when hovering seekbar (coming soon)", grp);
    m_chkHoverPreview->setEnabled(false);
    m_chkHoverPreview->setChecked(false);
    sLay->addWidget(m_chkHoverPreview);

    m_chkSeamless = new QCheckBox("Seamless / Gapless Playback", grp);
    sLay->addWidget(m_chkSeamless);

    layout->addWidget(grp);
    layout->addStretch(1);
    m_pages->addWidget(page);
}

void PreferencesDialogF5::buildVideoPage() {
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);

    auto *grp = new QGroupBox("Video Processing && Renderer", page);
    auto *vLay = new QVBoxLayout(grp);

    auto *hLay = new QHBoxLayout();
    hLay->addWidget(new QLabel("Hardware Decoder:"));
    m_comboHwdec = new QComboBox(grp);
    m_comboHwdec->addItem("auto-safe (VA-API / NVDEC / Vulkan)", "auto-safe");
    m_comboHwdec->addItem("vaapi (Intel / AMD Hardware)", "vaapi");
    m_comboHwdec->addItem("nvdec (NVIDIA Hardware)", "nvdec");
    m_comboHwdec->addItem("vulkan (Vulkan Video)", "vulkan");
    m_comboHwdec->addItem("no (Software Decoding)", "no");
    hLay->addWidget(m_comboHwdec);
    vLay->addLayout(hLay);

    auto *hdrLay = new QHBoxLayout();
    hdrLay->addWidget(new QLabel("HDR Tone-Mapping:"));
    m_comboHdr = new QComboBox(grp);
    m_comboHdr->addItems({"auto", "mobius", "hable", "reinhard", "bt.2390"});
    hdrLay->addWidget(m_comboHdr);
    vLay->addLayout(hdrLay);

    auto *scaleLay = new QHBoxLayout();
    scaleLay->addWidget(new QLabel("Scaling Algorithm:"));
    m_comboScaler = new QComboBox(grp);
    m_comboScaler->addItem("spline36 (Recommended - High Quality)", "spline36");
    m_comboScaler->addItem("ewa_lanczos (EWA Lanczos)", "ewa_lanczos");
    m_comboScaler->addItem("lanczos (Sharp)", "lanczos");
    m_comboScaler->addItem("bicubic (Balanced)", "bicubic");
    m_comboScaler->addItem("bilinear (Fast)", "bilinear");
    scaleLay->addWidget(m_comboScaler);
    vLay->addLayout(scaleLay);

    auto *deintLay = new QHBoxLayout();
    deintLay->addWidget(new QLabel("Deinterlacing:"));
    m_comboDeinterlace = new QComboBox(grp);
    m_comboDeinterlace->addItems({"no", "auto", "yes"});
    deintLay->addWidget(m_comboDeinterlace);
    vLay->addLayout(deintLay);

    m_chkDeband = new QCheckBox("Deband Filter (Reduces color banding)", grp);
    vLay->addWidget(m_chkDeband);

    m_chkSharpen = new QCheckBox("Sharpen / Unsharp Mask", grp);
    vLay->addWidget(m_chkSharpen);

    layout->addWidget(grp);
    layout->addStretch(1);
    m_pages->addWidget(page);
}

void PreferencesDialogF5::buildAudioPage() {
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);

    auto *grp = new QGroupBox("Audio Pipeline && Effects", page);
    auto *aLay = new QVBoxLayout(grp);

    auto *devLay = new QHBoxLayout();
    devLay->addWidget(new QLabel("Audio Output Device:"));
    m_comboAudioDevice = new QComboBox(grp);
    m_comboAudioDevice->addItem("auto (Default System Audio)", "auto");
    m_comboAudioDevice->addItem("pulse (PulseAudio)", "pulse");
    m_comboAudioDevice->addItem("pipewire (PipeWire)", "pipewire");
    m_comboAudioDevice->addItem("alsa (ALSA)", "alsa");
    devLay->addWidget(m_comboAudioDevice);
    aLay->addLayout(devLay);

    auto *volLay = new QHBoxLayout();
    volLay->addWidget(new QLabel("Max Volume Boost:"));
    m_spinMaxVolume = new QSpinBox(grp);
    m_spinMaxVolume->setRange(100, 200);
    m_spinMaxVolume->setValue(200);
    m_spinMaxVolume->setSuffix(" %");
    volLay->addWidget(m_spinMaxVolume);
    aLay->addLayout(volLay);

    auto *audioPrioLay = new QHBoxLayout();
    audioPrioLay->addWidget(new QLabel("Audio Language Priority:"));
    m_editAudioPriority = new QLineEdit("eng,kor,jpn,chi,spa", grp);
    m_editAudioPriority->setToolTip("Comma-separated language codes to prioritize (e.g. eng,kor,jpn,spa)");
    audioPrioLay->addWidget(m_editAudioPriority);
    aLay->addLayout(audioPrioLay);

    m_chkNorm = new QCheckBox("Dynamic Audio Normalizer (Dynaudnorm)", grp);
    aLay->addWidget(m_chkNorm);

    m_chkCrossfeed = new QCheckBox("Crossfeed Filter (Bauer bs2b headphone blend)", grp);
    aLay->addWidget(m_chkCrossfeed);

    m_chkSpdif = new QCheckBox("S/PDIF / HDMI Digital Bitstream Pass-through (AC3, DTS)", grp);
    aLay->addWidget(m_chkSpdif);

    layout->addWidget(grp);
    layout->addStretch(1);
    m_pages->addWidget(page);
}

void PreferencesDialogF5::buildSubtitlesPage() {
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);

    auto *grp = new QGroupBox("Subtitle Display && libass", page);
    auto *sLay = new QVBoxLayout(grp);

    auto *fontLay = new QHBoxLayout();
    fontLay->addWidget(new QLabel("Subtitle Font:"));
    m_comboFont = new QFontComboBox(grp);
    fontLay->addWidget(m_comboFont);
    sLay->addLayout(fontLay);

    auto *sizeLay = new QHBoxLayout();
    sizeLay->addWidget(new QLabel("Font Size:"));
    m_spinFontSize = new QSpinBox(grp);
    m_spinFontSize->setRange(16, 96);
    m_spinFontSize->setValue(45);
    sizeLay->addWidget(m_spinFontSize);
    sLay->addLayout(sizeLay);

    auto *posLay = new QHBoxLayout();
    posLay->addWidget(new QLabel("Vertical Margin:"));
    m_spinSubPos = new QSpinBox(grp);
    m_spinSubPos->setRange(0, 150);
    m_spinSubPos->setValue(100);
    m_spinSubPos->setSuffix(" %");
    posLay->addWidget(m_spinSubPos);
    sLay->addLayout(posLay);

    auto *colorLay = new QHBoxLayout();
    colorLay->addWidget(new QLabel("Font Color:"));
    m_btnSubColor = new QPushButton(grp);
    m_btnSubColor->setCursor(Qt::PointingHandCursor);
    m_btnSubColor->setFixedHeight(28);
    updateSubColorButton();
    connect(m_btnSubColor, &QPushButton::clicked, [this]() {
        QColor current(m_subColorHex);
        QColor chosen = QColorDialog::getColor(current, this, "Select Subtitle Color");
        if (chosen.isValid()) {
            m_subColorHex = chosen.name(QColor::HexRgb).toUpper();
            updateSubColorButton();
        }
    });
    colorLay->addWidget(m_btnSubColor);
    sLay->addLayout(colorLay);

    auto *prioLay = new QHBoxLayout();
    prioLay->addWidget(new QLabel("Language Priority:"));
    m_editSubPriority = new QLineEdit("eng,kor,jpn,chi,spa", grp);
    prioLay->addWidget(m_editSubPriority);
    sLay->addLayout(prioLay);

    layout->addWidget(grp);

    auto *apiGrp = new QGroupBox("Online Subtitle Providers (SubDL && Wyzie Subs)", page);
    auto *apiLay = new QVBoxLayout(apiGrp);

    auto *subdlLay = new QHBoxLayout();
    subdlLay->addWidget(new QLabel("SubDL API Key:"));
    m_editSubdlApiKey = new QLineEdit(apiGrp);
    m_editSubdlApiKey->setPlaceholderText("Enter SubDL API key (e.g. from subdl.com)...");
    subdlLay->addWidget(m_editSubdlApiKey);
    apiLay->addLayout(subdlLay);

    auto *wyzieLay = new QHBoxLayout();
    wyzieLay->addWidget(new QLabel("Wyzie Subs API Key:"));
    m_editWyzieApiKey = new QLineEdit(apiGrp);
    m_editWyzieApiKey->setPlaceholderText("Enter Wyzie Subs API key (optional)...");
    wyzieLay->addWidget(m_editWyzieApiKey);
    apiLay->addLayout(wyzieLay);

    layout->addWidget(apiGrp);
    layout->addStretch(1);
    m_pages->addWidget(page);
}

void PreferencesDialogF5::buildKeyboardPage() {
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);

    layout->addWidget(new QLabel("Keyboard Shortcuts Reference:"));

    m_tableShortcuts = new QTableWidget(this);
    m_tableShortcuts->setColumnCount(2);
    m_tableShortcuts->setHorizontalHeaderLabels({"Shortcut Key", "Assigned Action"});
    m_tableShortcuts->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_tableShortcuts->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_tableShortcuts->setSelectionBehavior(QAbstractItemView::SelectRows);

    QList<QPair<QString, QString>> shortcuts = {
        {"Space", "Play / Pause"},
        {"Ctrl+Space", "Stop"},
        {"F3 / Ctrl+O", "Open File(s)"},
        {"F2 / Ctrl+F", "Open Folder"},
        {"Ctrl+U", "Open URL / Stream"},
        {"Ctrl+V", "Open from Clipboard"},
        {"Ctrl+Shift+T", "Copy Playback Time to Clipboard"},
        {"Ctrl+Shift+C", "Copy Video Frame to Clipboard"},
        {"F5", "Open Preferences"},
        {"F7", "Open Control Panel"},
        {"F8", "Open Playlist"},
        {"H / Ctrl+B", "Bookmark Manager"},
        {"P", "Add Bookmark"},
        {"[", "A-B Repeat: Set Start Point (A)"},
        {"]", "A-B Repeat: Set End Point (B)"},
        {"\\", "A-B Repeat: Toggle / Clear"},
        {"PageUp / PageDown", "Previous / Next File"},
        {"Shift+PageUp / Down", "Previous / Next Chapter"},
        {"Z", "Playback Speed: Slower (-0.1x)"},
        {"X", "Playback Speed: Normal (1.0x)"},
        {"C", "Playback Speed: Faster (+0.1x)"},
        {"Left / Right", "Jump -5s / +5s"},
        {"Ctrl+Left / Right", "Jump -30s / +30s"},
        {"Shift+Left / Right", "Jump -60s / +60s"},
        {"Up / Down", "Volume Up / Down (2%)"},
        {"M", "Mute Audio"},
        {"A", "Cycle Audio Track"},
        {"L", "Cycle Subtitle Track"},
        {"S / Ctrl+H", "Toggle Deband Filter"},
        {"< / >", "Subtitle Delay -/+ 0.1s"},
        {"Ctrl+< / >", "Subtitle Delay -/+ 0.5s"},
        {"/", "Subtitle Delay Reset"},
        {"Alt+Up / Down", "Subtitle Position Shift"},
        {"Alt+PageUp / Down", "Subtitle Font Size Larger / Smaller"},
        {"Alt+E", "Subtitle Explorer & Editor"},
        {"Alt+S", "Save Subtitle Copy"},
        {"Ctrl+Alt+O", "Online Subtitle Search"},
        {"Ctrl+P", "Flip Video Vertically"},
        {"Ctrl+Z", "Flip Video Horizontally"},
        {"D / F", "Previous / Next Frame Step"},
        {"Ctrl+Shift+Left / Right", "Previous / Next Keyframe Step"},
        {"Alt+Shift+Left / Right / Up / Down", "Move Window to Screen Edge"},
        {"Alt+Shift+C", "Center Window on Screen"},
        {"Ctrl+E", "Take Screenshot"},
        {"Ctrl+G", "Video & Stream Recording"},
        {"Ctrl+Alt+G", "Burst Capture (10 Frames)"},
        {"Tab", "Playback Info & Stats OSD"},
        {"Enter", "Fullscreen Toggle"},
        {"Ctrl+Enter", "Stretch Fullscreen Toggle"},
        {"Ctrl+T", "Always on Top Toggle"},
        {"1, 2, 3, 4, 5", "Preset Window Sizes (50%, 100%, 150%, 200%, Fit)"},
        {"G", "Go To Time Dialog"},
        {"Ctrl+F1", "Media & Codec Information Dialog"}
    };

    m_tableShortcuts->setRowCount(shortcuts.size());
    for (int i = 0; i < shortcuts.size(); ++i) {
        m_tableShortcuts->setItem(i, 0, new QTableWidgetItem(shortcuts[i].first));
        m_tableShortcuts->setItem(i, 1, new QTableWidgetItem(shortcuts[i].second));
    }

    layout->addWidget(m_tableShortcuts);
    m_pages->addWidget(page);
}

void PreferencesDialogF5::buildMousePage() {
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);

    auto *grp = new QGroupBox("Mouse Actions", page);
    auto *mLay = new QVBoxLayout(grp);

    auto *row1 = new QHBoxLayout();
    row1->addWidget(new QLabel("Single Left Click:"));
    m_comboLeftClick = new QComboBox(grp);
    m_comboLeftClick->addItems({"Play / Pause", "Toggle Fullscreen", "None"});
    row1->addWidget(m_comboLeftClick);
    mLay->addLayout(row1);

    auto *row2 = new QHBoxLayout();
    row2->addWidget(new QLabel("Double Left Click:"));
    m_comboLeftDblClick = new QComboBox(grp);
    m_comboLeftDblClick->addItems({"Toggle Fullscreen", "Toggle Borderless", "Play / Pause"});
    row2->addWidget(m_comboLeftDblClick);
    mLay->addLayout(row2);

    auto *row3 = new QHBoxLayout();
    row3->addWidget(new QLabel("Mouse Wheel Scroll:"));
    m_comboWheel = new QComboBox(grp);
    m_comboWheel->addItems({"Adjust Volume (+/- 2%)", "Seek (+/- 5s)", "Zoom In / Out"});
    row3->addWidget(m_comboWheel);
    mLay->addLayout(row3);

    layout->addWidget(grp);
    layout->addStretch(1);
    m_pages->addWidget(page);
}

void PreferencesDialogF5::buildCapturePage() {
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);

    auto *grp = new QGroupBox("Screenshot && Recording", page);
    auto *cLay = new QVBoxLayout(grp);

    auto *row1 = new QHBoxLayout();
    row1->addWidget(new QLabel("Screenshot Image Format:"));
    m_comboShotFormat = new QComboBox(grp);
    m_comboShotFormat->addItems({"PNG (Lossless)", "JPEG (High quality)", "WEBP"});
    row1->addWidget(m_comboShotFormat);
    cLay->addLayout(row1);

    auto *row2 = new QHBoxLayout();
    row2->addWidget(new QLabel("Default Save Folder:"));
    m_editShotDir = new QLineEdit(grp);
    m_editShotDir->setText(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
    row2->addWidget(m_editShotDir);
    cLay->addLayout(row2);

    layout->addWidget(grp);
    layout->addStretch(1);
    m_pages->addWidget(page);
}

void PreferencesDialogF5::updateSubColorButton() {
    if (!m_btnSubColor) return;
    QColor c(m_subColorHex);
    QString textCol = (c.lightness() > 130) ? "#000000" : "#FFFFFF";
    m_btnSubColor->setText(QString("  %1 (Click to choose from palette)  ").arg(m_subColorHex));
    m_btnSubColor->setStyleSheet(QString(
        "QPushButton { background-color: %1; color: %2; font-weight: bold; border: 1px solid #555555; border-radius: 4px; padding: 4px 10px; }"
        "QPushButton:hover { border: 2px solid #0080ff; }"
    ).arg(m_subColorHex, textCol));
}

void PreferencesDialogF5::loadSettings() {
    QSettings s("PetPlayerLinux", "PetPlayer");

    // General
    m_chkResume->setChecked(s.value("general/resume", true).toBool());
    m_chkRememberSize->setChecked(s.value("general/rememberSize", true).toBool());
    m_chkPauseOnMinimize->setChecked(s.value("general/pauseOnMinimize", false).toBool());
    m_chkAlwaysOnTop->setChecked(s.value("general/alwaysOnTop", false).toBool());
    m_comboOpenFileBehavior->setCurrentIndex(s.value("general/addFolderFiles", false).toBool() ? 1 : 0);

    // Playback
    m_spinSeekStep->setValue(s.value("playback/seekStep", 5).toInt());
    m_spinSkipIntro->setValue(s.value("playback/skipIntro", 0).toInt());
    m_spinSkipOutro->setValue(s.value("playback/skipOutro", 0).toInt());
    int finishIdx = s.value("playback/finishActionIndex", 0).toInt();
    if (finishIdx >= 0 && finishIdx < m_comboFinishAction->count()) m_comboFinishAction->setCurrentIndex(finishIdx);
    bool autoPlayFolder = s.value("playback/autoPlayNextFolderVideo", true).toBool();
    m_chkAutoPlayFolder->setChecked(autoPlayFolder);
    int folderSortIdx = s.value("playback/folderSortMode", 0).toInt();
    if (folderSortIdx >= 0 && folderSortIdx < m_comboFolderSort->count()) m_comboFolderSort->setCurrentIndex(folderSortIdx);
    m_chkFolderLoop->setChecked(s.value("playback/folderLoop", false).toBool());
    m_comboFolderSort->setEnabled(autoPlayFolder);
    m_chkFolderLoop->setEnabled(autoPlayFolder);
    int winSizeIdx = s.value("playback/defaultWindowSize", 0).toInt();
    if (winSizeIdx >= 0 && winSizeIdx < m_comboWindowSize->count()) m_comboWindowSize->setCurrentIndex(winSizeIdx);
    m_chkHoverPreview->setChecked(s.value("playback/hoverPreview", true).toBool());
    m_chkSeamless->setChecked(s.value("playback/seamless", false).toBool());

    // Video
    QString hwdec = s.value("video/hwdec", "auto-safe").toString();
    int hwIdx = m_comboHwdec->findData(hwdec);
    if (hwIdx >= 0) m_comboHwdec->setCurrentIndex(hwIdx);

    QString hdr = s.value("video/hdr", "auto").toString();
    int hdrIdx = m_comboHdr->findText(hdr);
    if (hdrIdx >= 0) m_comboHdr->setCurrentIndex(hdrIdx);

    QString scaler = s.value("video/scaler", "spline36").toString();
    int scaleIdx = m_comboScaler->findData(scaler);
    if (scaleIdx >= 0) m_comboScaler->setCurrentIndex(scaleIdx);

    QString deint = s.value("video/deinterlace", "no").toString();
    int deintIdx = m_comboDeinterlace->findText(deint);
    if (deintIdx >= 0) m_comboDeinterlace->setCurrentIndex(deintIdx);

    m_chkDeband->setChecked(s.value("video/deband", false).toBool());
    m_chkSharpen->setChecked(s.value("video/sharpen", false).toBool());

    // Audio
    QString audioDev = s.value("audio/device", "auto").toString();
    int devIdx = m_comboAudioDevice->findData(audioDev);
    if (devIdx >= 0) m_comboAudioDevice->setCurrentIndex(devIdx);

    m_spinMaxVolume->setValue(s.value("audio/maxVolume", 200).toInt());
    m_editAudioPriority->setText(s.value("audio/priority", "eng,kor,jpn,chi,spa").toString());
    m_chkNorm->setChecked(s.value("audio/normalizer", false).toBool());
    m_chkCrossfeed->setChecked(s.value("audio/crossfeed", false).toBool());
    m_chkSpdif->setChecked(s.value("audio/spdif", false).toBool());

    // Subtitles
    QString fontFam = s.value("subtitles/fontFamily", "Sans Serif").toString();
    m_comboFont->setCurrentFont(QFont(fontFam));
    m_spinFontSize->setValue(s.value("subtitles/fontSize", 45).toInt());
    m_spinSubPos->setValue(s.value("subtitles/verticalMargin", 100).toInt());
    m_subColorHex = s.value("subtitles/colorHex", "#FFFF00").toString();
    updateSubColorButton();
    m_editSubPriority->setText(s.value("subtitles/priority", "eng,kor,jpn,chi,spa").toString());
    m_editSubdlApiKey->setText(s.value("subtitles/subdlApiKey", "").toString());
    m_editWyzieApiKey->setText(s.value("subtitles/wyzieApiKey", "").toString());

    // Capture
    int shotIdx = s.value("capture/formatIndex", 0).toInt();
    if (shotIdx >= 0 && shotIdx < m_comboShotFormat->count()) m_comboShotFormat->setCurrentIndex(shotIdx);
    m_editShotDir->setText(s.value("capture/saveDir", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)).toString());

    // Mouse
    m_comboLeftClick->setCurrentIndex(s.value("mouse/leftClick", 0).toInt());
    m_comboLeftDblClick->setCurrentIndex(s.value("mouse/leftDblClick", 0).toInt());
    m_comboWheel->setCurrentIndex(s.value("mouse/wheel", 0).toInt());
}

void PreferencesDialogF5::saveSettings() {
    QSettings s("PetPlayerLinux", "PetPlayer");

    // General
    s.setValue("general/resume", m_chkResume->isChecked());
    s.setValue("general/rememberSize", m_chkRememberSize->isChecked());
    s.setValue("general/pauseOnMinimize", m_chkPauseOnMinimize->isChecked());
    s.setValue("general/alwaysOnTop", m_chkAlwaysOnTop->isChecked());
    s.setValue("general/addFolderFiles", m_comboOpenFileBehavior->currentIndex() == 1);

    // Playback
    s.setValue("playback/seekStep", m_spinSeekStep->value());
    s.setValue("playback/skipIntro", m_spinSkipIntro->value());
    s.setValue("playback/skipOutro", m_spinSkipOutro->value());
    s.setValue("playback/finishActionIndex", m_comboFinishAction->currentIndex());
    s.setValue("playback/autoPlayNextFolderVideo", m_chkAutoPlayFolder->isChecked());
    s.setValue("playback/folderSortMode", m_comboFolderSort->currentData().toInt());
    s.setValue("playback/folderLoop", m_chkFolderLoop->isChecked());
    s.setValue("playback/defaultWindowSize", m_comboWindowSize->currentIndex());
    s.setValue("playback/hoverPreview", m_chkHoverPreview->isChecked());
    s.setValue("playback/seamless", m_chkSeamless->isChecked());

    // Video
    s.setValue("video/hwdec", m_comboHwdec->currentData().toString());
    s.setValue("video/hdr", m_comboHdr->currentText());
    s.setValue("video/scaler", m_comboScaler->currentData().toString());
    s.setValue("video/deinterlace", m_comboDeinterlace->currentText());
    s.setValue("video/deband", m_chkDeband->isChecked());
    s.setValue("video/sharpen", m_chkSharpen->isChecked());

    // Audio
    s.setValue("audio/device", m_comboAudioDevice->currentData().toString());
    s.setValue("audio/maxVolume", m_spinMaxVolume->value());
    s.setValue("audio/priority", m_editAudioPriority->text().trimmed());
    s.setValue("audio/normalizer", m_chkNorm->isChecked());
    s.setValue("audio/crossfeed", m_chkCrossfeed->isChecked());
    s.setValue("audio/spdif", m_chkSpdif->isChecked());

    // Subtitles
    s.setValue("subtitles/fontFamily", m_comboFont->currentFont().family());
    s.setValue("subtitles/fontSize", m_spinFontSize->value());
    s.setValue("subtitles/verticalMargin", m_spinSubPos->value());
    s.setValue("subtitles/colorHex", m_subColorHex);
    s.setValue("subtitles/priority", m_editSubPriority->text().trimmed());
    s.setValue("subtitles/subdlApiKey", m_editSubdlApiKey->text().trimmed());
    s.setValue("subtitles/wyzieApiKey", m_editWyzieApiKey->text().trimmed());

    // Capture
    s.setValue("capture/formatIndex", m_comboShotFormat->currentIndex());
    s.setValue("capture/saveDir", m_editShotDir->text().trimmed());

    // Mouse
    s.setValue("mouse/leftClick", m_comboLeftClick->currentIndex());
    s.setValue("mouse/leftDblClick", m_comboLeftDblClick->currentIndex());
    s.setValue("mouse/wheel", m_comboWheel->currentIndex());
    s.sync();
}

void PreferencesDialogF5::onApplyClicked() {
    saveSettings();
    emit settingsApplied();
}

void PreferencesDialogF5::onOkClicked() {
    saveSettings();
    emit settingsApplied();
    accept();
}
