#include "ContextMenu.h"
#include "MainWindow.h"
#include "MpvController.h"
#include <QFileDialog>
#include <QApplication>
#include <QClipboard>
#include <QActionGroup>

static QAction* addAct(QMenu *menu, const QString &text, auto slot, const QKeySequence &shortcut = QKeySequence()) {
    QAction *act = menu->addAction(text, slot);
    if (!shortcut.isEmpty()) act->setShortcut(shortcut);
    return act;
}

template<typename Receiver, typename Slot>
static QAction* addAct(QMenu *menu, const QString &text, Receiver *receiver, Slot slot, const QKeySequence &shortcut = QKeySequence()) {
    QAction *act = menu->addAction(text, receiver, slot);
    if (!shortcut.isEmpty()) act->setShortcut(shortcut);
    return act;
}

ContextMenu::ContextMenu(MainWindow *mw, QWidget *parent)
    : QMenu(parent ? parent : mw), m_mw(mw)
{
    buildMenu();
}

void ContextMenu::buildMenu() {
    auto *mpv = m_mw->getMpv();

    // 1. Open
    auto *mOpen = addMenu("Open...");
    addAct(mOpen, "Open File(s)...", m_mw, &MainWindow::openFileDialog, QKeySequence("Ctrl+O"));
    addAct(mOpen, "Open Folder...", m_mw, &MainWindow::openFolderDialog, QKeySequence("Ctrl+F"));
    addAct(mOpen, "Open URL / Network Stream...", m_mw, &MainWindow::openUrlDialog, QKeySequence("Ctrl+U"));
    addAct(mOpen, "Open from Clipboard", m_mw, &MainWindow::openFromClipboard, QKeySequence("Ctrl+V"));
    mOpen->addSeparator();
    addAct(mOpen, "Open DVD / Optical Disc...", [this, mpv]() {
        QString dir = QFileDialog::getExistingDirectory(m_mw, "Select DVD Directory or Drive");
        if (!dir.isEmpty()) mpv->openOpticalDisc(dir);
    });
    addAct(mOpen, "Open Capture Device (Webcam / Screen)...", m_mw, &MainWindow::openCaptureDeviceDialog);
    mOpen->addSeparator();
    addAct(mOpen, "Exit", m_mw, &QWidget::close, QKeySequence("Alt+F4"));

    // 2. Playback
    auto *mPlay = addMenu("Playback");
    addAct(mPlay, "Play / Pause", mpv, &MpvController::togglePause, QKeySequence("Space"));
    addAct(mPlay, "Stop", mpv, &MpvController::stop, QKeySequence("Ctrl+Space"));
    mPlay->addSeparator();
    addAct(mPlay, "Previous Channel / Item", m_mw, &MainWindow::playPrev, QKeySequence("Page Up"));
    addAct(mPlay, "Next Channel / Item", m_mw, &MainWindow::playNext, QKeySequence("Page Down"));
    addAct(mPlay, "Playlist / Channel List...", m_mw, &MainWindow::togglePlaylist, QKeySequence("F8"));
    mPlay->addSeparator();

    auto *mJump = mPlay->addMenu("Jump (Seek)");
    addAct(mJump, "Backward 5 Seconds", [this](){ m_mw->seekDelta(-5.0); }, QKeySequence("Left"));
    addAct(mJump, "Forward 5 Seconds", [this](){ m_mw->seekDelta(5.0); }, QKeySequence("Right"));
    addAct(mJump, "Backward 30 Seconds", [this](){ m_mw->seekDelta(-30.0); }, QKeySequence("Ctrl+Left"));
    addAct(mJump, "Forward 30 Seconds", [this](){ m_mw->seekDelta(30.0); }, QKeySequence("Ctrl+Right"));
    addAct(mJump, "Backward 1 Minute", [this](){ m_mw->seekDelta(-60.0); }, QKeySequence("Shift+Left"));
    addAct(mJump, "Forward 1 Minute", [this](){ m_mw->seekDelta(60.0); }, QKeySequence("Shift+Right"));
    mJump->addSeparator();
    addAct(mJump, "Previous Frame", mpv, &MpvController::frameBackStep, QKeySequence("D"));
    addAct(mJump, "Next Frame", mpv, &MpvController::frameStep, QKeySequence("F"));

    auto *mSpeed = mPlay->addMenu("Playback Speed");
    addAct(mSpeed, "Normal Speed (1.0x)", [this](){ m_mw->setSpeed(1.0); }, QKeySequence("X"));
    addAct(mSpeed, "Slower (-0.1x)", m_mw, &MainWindow::speedDown, QKeySequence("Z"));
    addAct(mSpeed, "Faster (+0.1x)", m_mw, &MainWindow::speedUp, QKeySequence("C"));

    auto *mAb = mPlay->addMenu("A-B Repeat");
    addAct(mAb, "Set Start Point [A]", mpv, &MpvController::setAbA, QKeySequence("["));
    addAct(mAb, "Set End Point [B]", mpv, &MpvController::setAbB, QKeySequence("]"));
    addAct(mAb, "Clear Repeat", mpv, &MpvController::clearAbRepeat, QKeySequence("\\"));

    auto *mChap = mPlay->addMenu("Chapters");
    addAct(mChap, "Next Chapter", mpv, &MpvController::nextChapter);
    addAct(mChap, "Previous Chapter", mpv, &MpvController::prevChapter);

    auto *mBm = mPlay->addMenu("Bookmarks");
    addAct(mBm, "Add Bookmark at Current Time", [mpv](){ mpv->addBookmark(); }, QKeySequence("P"));
    addAct(mBm, "Bookmark Manager...", m_mw, &MainWindow::openBookmarkDialog, QKeySequence("H"));

    mPlay->addSeparator();
    addAct(mPlay, "Go To Time...", m_mw, &MainWindow::openGotoTimeDialog, QKeySequence("G"));
    addAct(mPlay, "Copy Playback Time to Clipboard", m_mw, &MainWindow::copyCurrentTimeToClipboard, QKeySequence("Ctrl+Shift+T"));

    // 3. Subtitles
    auto *mSub = addMenu("Subtitles");
    addAct(mSub, "Cycle Subtitle Track", mpv, &MpvController::cycleSubtitleTrack, QKeySequence("L"));
    addAct(mSub, "Load External Subtitle...", [this, mpv]() {
        QString file = QFileDialog::getOpenFileName(m_mw, "Load External Subtitle", "", "Subtitles (*.srt *.ass *.ssa *.vtt *.smi *.sub);;All Files (*.*)");
        if (!file.isEmpty()) mpv->loadExternalSub(file);
    }, QKeySequence("Alt+O"));
    mSub->addSeparator();

    auto *mSubSync = mSub->addMenu("Subtitle Sync");
    addAct(mSubSync, "Delay 0.1s", [this](){ m_mw->adjustSubDelay(-0.1); }, QKeySequence("<"));
    addAct(mSubSync, "Advance 0.1s", [this](){ m_mw->adjustSubDelay(0.1); }, QKeySequence(">"));
    addAct(mSubSync, "Delay 0.5s", [this](){ m_mw->adjustSubDelay(-0.5); }, QKeySequence("Ctrl+<"));
    addAct(mSubSync, "Advance 0.5s", [this](){ m_mw->adjustSubDelay(0.5); }, QKeySequence("Ctrl+>"));
    addAct(mSubSync, "Reset Sync", [mpv](){ mpv->setSubDelay(0.0); }, QKeySequence("/"));

    auto *mSubPos = mSub->addMenu("Subtitle Position");
    addAct(mSubPos, "Move Up", [mpv](){ mpv->setSubPos(90); }, QKeySequence("Alt+Up"));
    addAct(mSubPos, "Move Down (Default)", [mpv](){ mpv->setSubPos(100); }, QKeySequence("Alt+Down"));

    auto *mSubSize = mSub->addMenu("Font Size");
    addAct(mSubSize, "Larger", [mpv](){ mpv->setSubFontSize(55); }, QKeySequence("Alt+Page Up"));
    addAct(mSubSize, "Smaller", [mpv](){ mpv->setSubFontSize(38); }, QKeySequence("Alt+Page Down"));

    mSub->addSeparator();
    addAct(mSub, "Save Subtitle Copy", mpv, &MpvController::saveSubtitleCopy, QKeySequence("Alt+S"));
    addAct(mSub, "Subtitle Explorer && Editor...", m_mw, &MainWindow::openSubtitleExplorerDialog, QKeySequence("Alt+E"));
    addAct(mSub, "Online Subtitle Search (SubDL, Wyzie, YTS)...", m_mw, &MainWindow::openOnlineSubtitlesDialog, QKeySequence("Ctrl+Alt+O"));
    addAct(mSub, "AI Audio Subtitle Generation (Whisper)...", m_mw, &MainWindow::openWhisperDialog);

    // 4. Video
    auto *mVideo = addMenu("Video");
    auto *mAspect = mVideo->addMenu("Aspect Ratio");
    addAct(mAspect, "Auto", [mpv](){ mpv->setAspectRatio("-1"); });
    addAct(mAspect, "16:9 (Widescreen)", [mpv](){ mpv->setAspectRatio("16:9"); });
    addAct(mAspect, "4:3 (Standard)", [mpv](){ mpv->setAspectRatio("4:3"); });
    addAct(mAspect, "2.35:1 (Cinemascope)", [mpv](){ mpv->setAspectRatio("2.35:1"); });
    addAct(mAspect, "1:1 (Square)", [mpv](){ mpv->setAspectRatio("1:1"); });

    auto *mRot = mVideo->addMenu("Rotation && Flip");
    addAct(mRot, "Rotate 0°", [mpv](){ mpv->setRotation(0); });
    addAct(mRot, "Rotate 90°", [mpv](){ mpv->setRotation(90); });
    addAct(mRot, "Rotate 180°", [mpv](){ mpv->setRotation(180); });
    addAct(mRot, "Rotate 270°", [mpv](){ mpv->setRotation(270); });
    mRot->addSeparator();
    addAct(mRot, "Flip Horizontally", [mpv](){ mpv->toggleFlipHorizontal(); }, QKeySequence("Ctrl+Z"));
    addAct(mRot, "Flip Vertically", [mpv](){ mpv->toggleFlipVertical(); }, QKeySequence("Ctrl+P"));

    auto *mEnhance = mVideo->addMenu("Enhancements && Filters");
    addAct(mEnhance, "Toggle Deband Filter", [mpv](){ mpv->toggleDeband(); }, QKeySequence("Ctrl+H"));
    addAct(mEnhance, "Toggle Sharpen Filter", [mpv](){ mpv->toggleSharpen(); });
    addAct(mEnhance, "Deinterlace (Yadif)", [mpv](){ mpv->setDeinterlace("yes"); });
    addAct(mEnhance, "Deinterlace Off", [mpv](){ mpv->setDeinterlace("no"); });

    auto *mHdr = mVideo->addMenu("HDR Tone-Mapping");
    addAct(mHdr, "Auto", [mpv](){ mpv->setHdrToneMapping("auto"); });
    addAct(mHdr, "Mobius", [mpv](){ mpv->setHdrToneMapping("mobius"); });
    addAct(mHdr, "Hable", [mpv](){ mpv->setHdrToneMapping("hable"); });
    addAct(mHdr, "Reinhard", [mpv](){ mpv->setHdrToneMapping("reinhard"); });
    addAct(mHdr, "BT.2390", [mpv](){ mpv->setHdrToneMapping("bt.2390"); });

    auto *m3dSub = mVideo->addMenu("3D Video Mode");
    connect(m3dSub, &QMenu::aboutToShow, this, [this, m3dSub]() {
        populate3dMenu(m3dSub);
    });
    populate3dMenu(m3dSub);
    addAct(mVideo, "Toggle 360° VR View", [mpv](){ mpv->toggle360Vr(); });

    mVideo->addSeparator();
    addAct(mVideo, "Capture Screenshot", m_mw, &MainWindow::takeScreenshot, QKeySequence("Ctrl+E"));
    addAct(mVideo, "Burst Capture (10 Frames)", [mpv](){ mpv->burstCapture(10, 200); }, QKeySequence("Ctrl+Alt+G"));
    addAct(mVideo, "Record Video && Stream...", m_mw, &MainWindow::openVideoRecordDialog, QKeySequence("Ctrl+G"));
    addAct(mVideo, "Thumbnail Sheet Creator...", m_mw, &MainWindow::openThumbnailSheetDialog);

    // 5. 3D Video Mode (First-class top-level menu)
    auto *m3dTop = addMenu("3D Video Mode");
    connect(m3dTop, &QMenu::aboutToShow, this, [this, m3dTop]() {
        populate3dMenu(m3dTop);
    });
    populate3dMenu(m3dTop);

    // 6. Audio
    auto *mAudio = addMenu("Audio");
    addAct(mAudio, "Cycle Audio Track", mpv, &MpvController::cycleAudioTrack, QKeySequence("A"));
    mAudio->addSeparator();
    addAct(mAudio, "Volume Up (+2%)", [this](){ m_mw->adjustVolume(2); }, QKeySequence("Up"));
    addAct(mAudio, "Volume Down (-2%)", [this](){ m_mw->adjustVolume(-2); }, QKeySequence("Down"));
    addAct(mAudio, "Mute / Unmute", mpv, &MpvController::toggleMute, QKeySequence("M"));
    mAudio->addSeparator();
    addAct(mAudio, "Advance 0.1s", [this](){ m_mw->adjustAudioDelay(0.1); }, QKeySequence("Shift+>"));
    addAct(mAudio, "Delay 0.1s", [this](){ m_mw->adjustAudioDelay(-0.1); }, QKeySequence("Shift+<"));
    mAudio->addSeparator();

    auto *mEq = mAudio->addMenu("Equalizer Presets");
    addAct(mEq, "Flat (Default)", [mpv](){ mpv->applyEqualizerPreset("Flat"); });
    addAct(mEq, "Rock", [mpv](){ mpv->applyEqualizerPreset("Rock"); });
    addAct(mEq, "Pop", [mpv](){ mpv->applyEqualizerPreset("Pop"); });
    addAct(mEq, "Jazz", [mpv](){ mpv->applyEqualizerPreset("Jazz"); });
    addAct(mEq, "Classical", [mpv](){ mpv->applyEqualizerPreset("Classical"); });
    addAct(mEq, "Bass Boost", [mpv](){ mpv->applyEqualizerPreset("Bass Boost"); });
    addAct(mEq, "Vocal", [mpv](){ mpv->applyEqualizerPreset("Vocal"); });

    addAct(mAudio, "Toggle Dynamic Normalizer", [mpv](){ mpv->toggleNormalizer(); });
    addAct(mAudio, "Toggle Crossfeed (Headphones)", [mpv](){ mpv->setCrossfeedEnabled(!mpv->isCrossfeedEnabled()); });
    addAct(mAudio, "Toggle S/PDIF Pass-through", [mpv](){ mpv->toggleAudioSpdif(); });

    // 6. Window
    auto *mWin = addMenu("Window");
    addAct(mWin, "Fullscreen", m_mw, &MainWindow::toggleFullscreen, QKeySequence("Enter"));
    addAct(mWin, "Stretch Fullscreen", m_mw, &MainWindow::toggleFullscreenStretch, QKeySequence("Ctrl+Enter"));
    addAct(mWin, "Borderless Fullscreen", m_mw, &MainWindow::toggleBorderless);
    mWin->addSeparator();
    addAct(mWin, "50% Window Size", [this](){ m_mw->setWindowPreset(0.5); }, QKeySequence("1"));
    addAct(mWin, "100% Original Size", [this](){ m_mw->setWindowPreset(1.0); }, QKeySequence("2"));
    addAct(mWin, "150% Window Size", [this](){ m_mw->setWindowPreset(1.5); }, QKeySequence("3"));
    addAct(mWin, "200% Window Size", [this](){ m_mw->setWindowPreset(2.0); }, QKeySequence("4"));
    addAct(mWin, "Fit to Screen", [this](){ m_mw->setWindowPreset(0.0); }, QKeySequence("5"));
    mWin->addSeparator();
    addAct(mWin, "Toggle Always on Top", [this](){
        m_mw->setAlwaysOnTop(!m_mw->isAlwaysOnTop());
    }, QKeySequence("Ctrl+T"));

    // 7. Tools & Panels
    addSeparator();
    addAct(this, "Control Panel (F7)", m_mw, &MainWindow::toggleControlPanel, QKeySequence("F7"));
    addAct(this, "Playlist (F8)", m_mw, &MainWindow::togglePlaylist, QKeySequence("F8"));
    addAct(this, "Bookmark Manager (H)", m_mw, &MainWindow::openBookmarkDialog, QKeySequence("H"));
    addAct(this, "Subtitle Explorer (Alt+E)", m_mw, &MainWindow::openSubtitleExplorerDialog, QKeySequence("Alt+E"));
    addAct(this, "Video Recording (Ctrl+G)", m_mw, &MainWindow::openVideoRecordDialog, QKeySequence("Ctrl+G"));
    addAct(this, "Sleep Timer && Auto-Shutdown...", m_mw, &MainWindow::openSleepTimerDialog);
    addAct(this, "Media && Codec Information", m_mw, &MainWindow::openCodecInfoDialog, QKeySequence("Ctrl+F1"));
    addSeparator();
    addAct(this, "Preferences...", m_mw, &MainWindow::openPreferences, QKeySequence("F5"));
}

void ContextMenu::populate3dMenu(QMenu *m3d) {
    if (!m3d || !m_mw) return;
    m3d->clear();
    auto *mpv = m_mw->getMpv();
    if (!mpv) return;

    // 1. Enable / Disable
    auto *actToggle = m3d->addAction(mpv->is3dEnabled() ? "3D Video Mode: Enabled" : "3D Video Mode: Disabled", [this, mpv]() {
        mpv->toggle3d();
        m_mw->update3dState();
    });
    actToggle->setCheckable(true);
    actToggle->setChecked(mpv->is3dEnabled());
    actToggle->setShortcut(QKeySequence("J"));

    m3d->addSeparator();

    // 2. 3D Source (Input) Format
    auto *mIn = m3d->addMenu("3D Source (Input) Format");
    auto *grpIn = new QActionGroup(mIn);
    struct InOpt { const char *label; const char *code; };
    static const InOpt inOpts[] = {
        {"Side by Side (Half) (Default)", "sbs2l"},
        {"Side by Side (Full)", "sbsl"},
        {"Top and Bottom (Half)", "ab2l"},
        {"Top and Bottom (Full)", "abl"},
        {"Row Interlaced", "irl"},
        {"Column Interlaced", "icl"}
    };
    for (const auto &opt : inOpts) {
        auto *act = mIn->addAction(opt.label, [this, mpv, code = QString(opt.code)]() {
            mpv->set3dInputFormat(code);
            m_mw->update3dState();
        });
        act->setCheckable(true);
        act->setChecked(mpv->get3dInputFormat() == opt.code);
        grpIn->addAction(act);
    }

    // 3. 3D Display (Output) Format
    auto *mOut = m3d->addMenu("3D Display (Output) Format");
    auto *grpOut = new QActionGroup(mOut);

    auto *sec2d = mOut->addAction("--- 2D Viewing ---");
    sec2d->setEnabled(false);
    static const InOpt out2dOpts[] = {
        {"2D Image (Left Eye)", "ml"},
        {"2D Image (Right Eye)", "mr"}
    };
    for (const auto &opt : out2dOpts) {
        auto *act = mOut->addAction(opt.label, [this, mpv, code = QString(opt.code)]() {
            mpv->set3dOutputFormat(code);
            m_mw->update3dState();
        });
        act->setCheckable(true);
        act->setChecked(mpv->get3dOutputFormat() == opt.code);
        grpOut->addAction(act);
    }

    auto *secAnaglyph = mOut->addAction("--- Anaglyph (3D Glasses) ---");
    secAnaglyph->setEnabled(false);
    static const InOpt outAnaglyphOpts[] = {
        {"Red / Cyan Anaglyph (Optimized Dubois)", "arcd"},
        {"Red / Cyan Anaglyph (Full Color)", "arcc"},
        {"Red / Cyan Anaglyph (Half Color)", "arch"},
        {"Red / Cyan Anaglyph (Monochrome)", "arcg"},
        {"Green / Magenta Anaglyph (Dubois)", "agmd"},
        {"Amber / Blue Anaglyph (Dubois)", "aybd"}
    };
    for (const auto &opt : outAnaglyphOpts) {
        auto *act = mOut->addAction(opt.label, [this, mpv, code = QString(opt.code)]() {
            mpv->set3dOutputFormat(code);
            m_mw->update3dState();
        });
        act->setCheckable(true);
        act->setChecked(mpv->get3dOutputFormat() == opt.code);
        grpOut->addAction(act);
    }

    auto *secDisplay = mOut->addAction("--- 3D Display / Device ---");
    secDisplay->setEnabled(false);
    static const InOpt outDisplayOpts[] = {
        {"Side by Side (Half)", "sbs2l"},
        {"Side by Side (Full)", "sbsl"},
        {"Top and Bottom (Half)", "ab2l"},
        {"Top and Bottom (Full)", "abl"},
        {"Row Interlaced", "irl"},
        {"Checkerboard", "chl"}
    };
    for (const auto &opt : outDisplayOpts) {
        auto *act = mOut->addAction(opt.label, [this, mpv, code = QString(opt.code)]() {
            mpv->set3dOutputFormat(code);
            m_mw->update3dState();
        });
        act->setCheckable(true);
        act->setChecked(mpv->get3dOutputFormat() == opt.code);
        grpOut->addAction(act);
    }

    m3d->addSeparator();

    // 4. Swap Left / Right (Invert Eyes)
    auto *actSwap = m3d->addAction("Swap Left / Right (Invert Views)", [this, mpv]() {
        mpv->toggle3dSwap();
        m_mw->update3dState();
    });
    actSwap->setCheckable(true);
    actSwap->setChecked(mpv->is3dSwap());

    m3d->addSeparator();

    // 5. Quick Presets
    auto *mQuick = m3d->addMenu("Quick 3D Presets");
    mQuick->addAction("Side-by-Side → Red/Cyan Anaglyph", [this, mpv]() {
        mpv->set3dPreset("sbs2l", "arcd");
        m_mw->update3dState();
    });
    mQuick->addAction("Side-by-Side → 2D (Left Eye)", [this, mpv]() {
        mpv->set3dPreset("sbs2l", "ml");
        m_mw->update3dState();
    });
    mQuick->addAction("Top-and-Bottom → Red/Cyan Anaglyph", [this, mpv]() {
        mpv->set3dPreset("ab2l", "arcd");
        m_mw->update3dState();
    });
    mQuick->addAction("Top-and-Bottom → 2D (Left Eye)", [this, mpv]() {
        mpv->set3dPreset("ab2l", "ml");
        m_mw->update3dState();
    });
}

