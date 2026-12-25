#include "ControlPanelF7.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QPushButton>
#include <QSettings>
#include <QKeyEvent>

ControlPanelF7::ControlPanelF7(QWidget *parent)
    : QWidget(parent, Qt::Tool)
{
    setWindowTitle("Control Panel - Pet Player (F7)");
    setFixedSize(340, 480);
    setObjectName("ControlPanelF7");

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(6, 6, 6, 6);

    m_tabs = new QTabWidget(this);
    mainLayout->addWidget(m_tabs);

    setupVideoTab();
    setupAudioTab();
    setupSubtitleTab();
    setupPlaybackTab();

    reloadSettings();
}

void ControlPanelF7::setupVideoTab() {
    auto *tab = new QWidget(this);
    auto *layout = new QVBoxLayout(tab);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);

    auto *grid = new QGridLayout();

    // Brightness
    grid->addWidget(new QLabel("Brightness:"), 0, 0);
    m_sliderBright = new QSlider(Qt::Horizontal);
    m_sliderBright->setRange(-100, 100);
    m_sliderBright->setValue(0);
    connect(m_sliderBright, &QSlider::valueChanged, this, &ControlPanelF7::onColorSliderChanged);
    grid->addWidget(m_sliderBright, 0, 1);

    // Contrast
    grid->addWidget(new QLabel("Contrast:"), 1, 0);
    m_sliderContrast = new QSlider(Qt::Horizontal);
    m_sliderContrast->setRange(-100, 100);
    m_sliderContrast->setValue(0);
    connect(m_sliderContrast, &QSlider::valueChanged, this, &ControlPanelF7::onColorSliderChanged);
    grid->addWidget(m_sliderContrast, 1, 1);

    // Saturation
    grid->addWidget(new QLabel("Saturation:"), 2, 0);
    m_sliderSat = new QSlider(Qt::Horizontal);
    m_sliderSat->setRange(-100, 100);
    m_sliderSat->setValue(0);
    connect(m_sliderSat, &QSlider::valueChanged, this, &ControlPanelF7::onColorSliderChanged);
    grid->addWidget(m_sliderSat, 2, 1);

    // Hue
    grid->addWidget(new QLabel("Hue:"), 3, 0);
    m_sliderHue = new QSlider(Qt::Horizontal);
    m_sliderHue->setRange(-100, 100);
    m_sliderHue->setValue(0);
    connect(m_sliderHue, &QSlider::valueChanged, this, &ControlPanelF7::onColorSliderChanged);
    grid->addWidget(m_sliderHue, 3, 1);

    layout->addLayout(grid);

    auto *chkLayout = new QGridLayout();
    m_chkDeinterlace = new QCheckBox("Deinterlace", this);
    connect(m_chkDeinterlace, &QCheckBox::toggled, this, &ControlPanelF7::deinterlaceToggled);
    chkLayout->addWidget(m_chkDeinterlace, 0, 0);

    m_chkDeband = new QCheckBox("Deband Filter", this);
    connect(m_chkDeband, &QCheckBox::toggled, this, &ControlPanelF7::debandToggled);
    chkLayout->addWidget(m_chkDeband, 0, 1);

    m_chkSharpen = new QCheckBox("Sharpen", this);
    connect(m_chkSharpen, &QCheckBox::toggled, this, &ControlPanelF7::sharpenToggled);
    chkLayout->addWidget(m_chkSharpen, 1, 0);

    m_chkFlipH = new QCheckBox("Flip Horizontal", this);
    connect(m_chkFlipH, &QCheckBox::toggled, this, &ControlPanelF7::flipHToggled);
    chkLayout->addWidget(m_chkFlipH, 1, 1);

    m_chkFlipV = new QCheckBox("Flip Vertical", this);
    connect(m_chkFlipV, &QCheckBox::toggled, this, &ControlPanelF7::flipVToggled);
    chkLayout->addWidget(m_chkFlipV, 2, 0);
    layout->addLayout(chkLayout);

    layout->addStretch(1);

    auto *btnReset = new QPushButton("Reset Video", this);
    connect(btnReset, &QPushButton::clicked, [this]() {
        m_sliderBright->setValue(0);
        m_sliderContrast->setValue(0);
        m_sliderSat->setValue(0);
        m_sliderHue->setValue(0);
        m_chkDeinterlace->setChecked(false);
        m_chkDeband->setChecked(false);
        m_chkSharpen->setChecked(false);
        m_chkFlipH->setChecked(false);
        m_chkFlipV->setChecked(false);
        emit videoResetRequested();
    });
    layout->addWidget(btnReset);

    m_tabs->addTab(tab, "Video");
}

void ControlPanelF7::onColorSliderChanged() {
    emit colorChanged(m_sliderBright->value(), m_sliderContrast->value(), m_sliderSat->value(), m_sliderHue->value());
}

void ControlPanelF7::setupAudioTab() {
    auto *tab = new QWidget(this);
    auto *layout = new QVBoxLayout(tab);
    layout->setContentsMargins(6, 6, 6, 6);

    auto *topRow = new QHBoxLayout();
    m_chkEq = new QCheckBox("Enable EQ", this);
    connect(m_chkEq, &QCheckBox::toggled, this, [this](bool en) {
        emit eqToggled(en);
        QSettings s("PetPlayerLinux", "PetPlayer");
        s.setValue("audio/eqEnabled", en);
    });
    topRow->addWidget(m_chkEq);

    m_comboPresets = new QComboBox(this);
    m_comboPresets->addItems({"Flat", "Rock", "Pop", "Classical", "Techno", "Voice", "Bass Boost"});
    connect(m_comboPresets, &QComboBox::currentTextChanged, this, &ControlPanelF7::onPresetSelected);
    topRow->addWidget(m_comboPresets);
    layout->addLayout(topRow);

    auto *eqLayout = new QHBoxLayout();
    eqLayout->setSpacing(2);
    QStringList labels = {"31", "62", "125", "250", "500", "1k", "2k", "4k", "8k", "16k"};

    for (const QString &lblText : labels) {
        auto *col = new QVBoxLayout();
        auto *slider = new QSlider(Qt::Vertical, this);
        slider->setRange(-12, 12);
        slider->setValue(0);
        slider->setFixedHeight(140);
        connect(slider, &QSlider::valueChanged, this, &ControlPanelF7::onEqSliderChanged);
        m_eqSliders.append(slider);

        col->addWidget(slider, 0, Qt::AlignCenter);
        auto *lbl = new QLabel(lblText, this);
        lbl->setStyleSheet("font-size: 9px; color: #888888;");
        col->addWidget(lbl, 0, Qt::AlignCenter);
        eqLayout->addLayout(col);
    }
    layout->addLayout(eqLayout);

    m_chkNorm = new QCheckBox("Dynamic Audio Normalizer", this);
    connect(m_chkNorm, &QCheckBox::toggled, this, [this](bool en) {
        emit normalizerToggled(en);
        QSettings s("PetPlayerLinux", "PetPlayer");
        s.setValue("audio/normalizer", en);
    });
    layout->addWidget(m_chkNorm);

    m_chkCrossfeed = new QCheckBox("Headphone Crossfeed (Natural Stereo)", this);
    connect(m_chkCrossfeed, &QCheckBox::toggled, this, [this](bool en) {
        emit crossfeedToggled(en);
        QSettings s("PetPlayerLinux", "PetPlayer");
        s.setValue("audio/crossfeed", en);
    });
    layout->addWidget(m_chkCrossfeed);

    m_tabs->addTab(tab, "Audio");
}

void ControlPanelF7::onEqSliderChanged() {
    QList<double> bands;
    QList<QVariant> qvBands;
    for (auto *s : m_eqSliders) {
        bands.append(static_cast<double>(s->value()));
        qvBands.append(s->value());
    }
    QSettings s("PetPlayerLinux", "PetPlayer");
    s.setValue("audio/eqBands", qvBands);
    emit eqBandsChanged(bands);
}

void ControlPanelF7::onPresetSelected(const QString &name) {
    QList<double> vals;
    if (name == "Rock") vals = {4.5, 3.0, 1.5, 0.0, -1.0, -0.5, 1.5, 3.0, 4.0, 4.5};
    else if (name == "Pop") vals = {-1.5, -1.0, 0.0, 2.0, 4.0, 3.5, 1.0, -0.5, -1.0, -1.5};
    else if (name == "Classical") vals = {4.5, 3.5, 2.5, 1.5, -1.0, -1.0, 0.0, 1.5, 3.0, 3.5};
    else if (name == "Techno") vals = {5.0, 4.0, 0.0, -3.0, -2.5, 0.0, 5.0, 6.0, 6.0, 5.5};
    else if (name == "Voice") vals = {-2.0, -3.0, -1.0, 2.0, 4.5, 4.5, 3.0, 1.0, -1.0, -2.5};
    else if (name == "Bass Boost") vals = {7.0, 5.5, 3.5, 1.5, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    else vals = QList<double>(10, 0.0);

    for (int i = 0; i < m_eqSliders.size() && i < vals.size(); ++i) {
        m_eqSliders[i]->blockSignals(true);
        m_eqSliders[i]->setValue(static_cast<int>(vals[i]));
        m_eqSliders[i]->blockSignals(false);
    }
    emit eqBandsChanged(vals);
}

void ControlPanelF7::setupSubtitleTab() {
    auto *tab = new QWidget(this);
    auto *layout = new QVBoxLayout(tab);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);

    auto *delayLayout = new QHBoxLayout();
    delayLayout->addWidget(new QLabel("Subtitle Delay:"));
    m_spinSubDelay = new QDoubleSpinBox(this);
    m_spinSubDelay->setRange(-60.0, 60.0);
    m_spinSubDelay->setSingleStep(0.1);
    m_spinSubDelay->setSuffix(" s");
    connect(m_spinSubDelay, &QDoubleSpinBox::valueChanged, this, &ControlPanelF7::subDelayChanged);
    delayLayout->addWidget(m_spinSubDelay);

    auto *btnResetDelay = new QPushButton("Reset", this);
    connect(btnResetDelay, &QPushButton::clicked, [this]() {
        m_spinSubDelay->setValue(0.0);
    });
    delayLayout->addWidget(btnResetDelay);
    layout->addLayout(delayLayout);

    auto *fontLayout = new QHBoxLayout();
    fontLayout->addWidget(new QLabel("Font Size:"));
    m_sliderSubFont = new QSlider(Qt::Horizontal, this);
    m_sliderSubFont->setRange(20, 80);
    m_sliderSubFont->setValue(28);
    connect(m_sliderSubFont, &QSlider::valueChanged, this, [this](int v) {
        emit subFontSizeChanged(v);
        QSettings s("PetPlayerLinux", "PetPlayer");
        s.setValue("subtitles/fontSize", v);
    });
    fontLayout->addWidget(m_sliderSubFont);
    layout->addLayout(fontLayout);

    auto *posLayout = new QHBoxLayout();
    posLayout->addWidget(new QLabel("Vertical Margin:"));
    m_sliderSubPos = new QSlider(Qt::Horizontal, this);
    m_sliderSubPos->setRange(0, 150);
    {
        QSettings s("PetPlayerLinux", "PetPlayer");
        m_sliderSubPos->setValue(s.value("subtitles/verticalMargin", 100).toInt());
    }
    connect(m_sliderSubPos, &QSlider::valueChanged, [this](int v) {
        emit subPosChanged(v);
        QSettings s("PetPlayerLinux", "PetPlayer");
        s.setValue("subtitles/verticalMargin", v);
    });
    posLayout->addWidget(m_sliderSubPos);
    layout->addLayout(posLayout);

    auto *alignLayout = new QHBoxLayout();
    alignLayout->addWidget(new QLabel("Alignment:"));
    m_comboSubAlign = new QComboBox(this);
    m_comboSubAlign->addItems({"bottom", "top", "center"});
    connect(m_comboSubAlign, &QComboBox::currentTextChanged, this, &ControlPanelF7::subAlignChanged);
    alignLayout->addWidget(m_comboSubAlign);
    layout->addLayout(alignLayout);

    layout->addStretch(1);
    m_tabs->addTab(tab, "Subtitles");
}

void ControlPanelF7::setupPlaybackTab() {
    auto *tab = new QWidget(this);
    auto *layout = new QVBoxLayout(tab);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);

    m_lblSpeed = new QLabel("Speed: 1.00x", this);
    layout->addWidget(m_lblSpeed);

    m_sliderSpeed = new QSlider(Qt::Horizontal, this);
    m_sliderSpeed->setRange(1, 160); // 0.1x to 16.0x
    m_sliderSpeed->setValue(10);
    connect(m_sliderSpeed, &QSlider::valueChanged, this, &ControlPanelF7::onSpeedSliderChanged);
    layout->addWidget(m_sliderSpeed);

    auto *btnNormalSpeed = new QPushButton("1.0x Normal Speed", this);
    connect(btnNormalSpeed, &QPushButton::clicked, [this]() {
        m_sliderSpeed->setValue(10);
    });
    layout->addWidget(btnNormalSpeed);

    layout->addWidget(new QLabel("A-B Repeat Control:"));
    auto *abLayout = new QHBoxLayout();

    auto *btnA = new QPushButton("Set [A]", this);
    connect(btnA, &QPushButton::clicked, this, &ControlPanelF7::abAClicked);
    abLayout->addWidget(btnA);

    auto *btnB = new QPushButton("Set [B]", this);
    connect(btnB, &QPushButton::clicked, this, &ControlPanelF7::abBClicked);
    abLayout->addWidget(btnB);

    auto *btnClear = new QPushButton("Clear", this);
    connect(btnClear, &QPushButton::clicked, this, &ControlPanelF7::abClearClicked);
    abLayout->addWidget(btnClear);

    layout->addLayout(abLayout);

    auto *skipLayout = new QGridLayout();
    skipLayout->addWidget(new QLabel("Skip Intro (sec):"), 0, 0);
    m_spinSkipIntro = new QSpinBox(this);
    m_spinSkipIntro->setRange(0, 300);
    m_spinSkipIntro->setValue(0);
    connect(m_spinSkipIntro, &QSpinBox::valueChanged, this, [this](int v) {
        emit skipIntroChanged(v);
        QSettings s("PetPlayerLinux", "PetPlayer");
        s.setValue("playback/skipIntro", v);
    });
    skipLayout->addWidget(m_spinSkipIntro, 0, 1);

    skipLayout->addWidget(new QLabel("Skip Outro (sec):"), 1, 0);
    m_spinSkipOutro = new QSpinBox(this);
    m_spinSkipOutro->setRange(0, 300);
    m_spinSkipOutro->setValue(0);
    connect(m_spinSkipOutro, &QSpinBox::valueChanged, this, [this](int v) {
        emit skipOutroChanged(v);
        QSettings s("PetPlayerLinux", "PetPlayer");
        s.setValue("playback/skipOutro", v);
    });
    skipLayout->addWidget(m_spinSkipOutro, 1, 1);
    layout->addLayout(skipLayout);

    layout->addStretch(1);
    m_tabs->addTab(tab, "Playback");
}

void ControlPanelF7::reloadSettings() {
    QSettings s("PetPlayerLinux", "PetPlayer");
    if (m_spinSkipIntro) {
        m_spinSkipIntro->blockSignals(true);
        m_spinSkipIntro->setValue(s.value("playback/skipIntro", 0).toInt());
        m_spinSkipIntro->blockSignals(false);
    }
    if (m_spinSkipOutro) {
        m_spinSkipOutro->blockSignals(true);
        m_spinSkipOutro->setValue(s.value("playback/skipOutro", 0).toInt());
        m_spinSkipOutro->blockSignals(false);
    }
    if (m_sliderSubFont) {
        m_sliderSubFont->blockSignals(true);
        m_sliderSubFont->setValue(s.value("subtitles/fontSize", 28).toInt());
        m_sliderSubFont->blockSignals(false);
    }
    if (m_sliderSubPos) {
        m_sliderSubPos->blockSignals(true);
        m_sliderSubPos->setValue(s.value("subtitles/verticalMargin", 100).toInt());
        m_sliderSubPos->blockSignals(false);
    }
    if (m_chkEq) {
        m_chkEq->blockSignals(true);
        m_chkEq->setChecked(s.value("audio/eqEnabled", false).toBool());
        m_chkEq->blockSignals(false);
    }
    QList<QVariant> savedBands = s.value("audio/eqBands").toList();
    if (savedBands.size() == m_eqSliders.size()) {
        for (int i = 0; i < m_eqSliders.size(); ++i) {
            m_eqSliders[i]->blockSignals(true);
            m_eqSliders[i]->setValue(savedBands[i].toInt());
            m_eqSliders[i]->blockSignals(false);
        }
    }
    if (m_chkNorm) {
        m_chkNorm->blockSignals(true);
        m_chkNorm->setChecked(s.value("audio/normalizer", false).toBool());
        m_chkNorm->blockSignals(false);
    }
    if (m_chkCrossfeed) {
        m_chkCrossfeed->blockSignals(true);
        m_chkCrossfeed->setChecked(s.value("audio/crossfeed", false).toBool());
        m_chkCrossfeed->blockSignals(false);
    }
}

void ControlPanelF7::onSpeedSliderChanged(int val) {
    double speed = val / 10.0;
    m_lblSpeed->setText(QString("Speed: %1x").arg(speed, 0, 'f', 2));
    emit speedChanged(speed);
}

void ControlPanelF7::syncSpeed(double speed) {
    if (m_sliderSpeed) {
        int val = static_cast<int>(std::round(speed * 10.0));
        m_sliderSpeed->blockSignals(true);
        m_sliderSpeed->setValue(val);
        m_sliderSpeed->blockSignals(false);
    }
    if (m_lblSpeed) {
        m_lblSpeed->setText(QString("Speed: %1x").arg(speed, 0, 'f', 2));
    }
}

void ControlPanelF7::syncColorControls(int b, int c, int s, int h) {
    if (m_sliderBright) { m_sliderBright->blockSignals(true); m_sliderBright->setValue(b); m_sliderBright->blockSignals(false); }
    if (m_sliderContrast) { m_sliderContrast->blockSignals(true); m_sliderContrast->setValue(c); m_sliderContrast->blockSignals(false); }
    if (m_sliderSat) { m_sliderSat->blockSignals(true); m_sliderSat->setValue(s); m_sliderSat->blockSignals(false); }
    if (m_sliderHue) { m_sliderHue->blockSignals(true); m_sliderHue->setValue(h); m_sliderHue->blockSignals(false); }
}

void ControlPanelF7::syncSubFontSize(int size) {
    if (m_sliderSubFont) {
        m_sliderSubFont->blockSignals(true);
        m_sliderSubFont->setValue(size);
        m_sliderSubFont->blockSignals(false);
    }
}

void ControlPanelF7::syncSubPos(int pos) {
    if (m_sliderSubPos) {
        m_sliderSubPos->blockSignals(true);
        m_sliderSubPos->setValue(pos);
        m_sliderSubPos->blockSignals(false);
    }
}

void ControlPanelF7::syncSubDelay(double delay) {
    if (m_spinSubDelay) {
        m_spinSubDelay->blockSignals(true);
        m_spinSubDelay->setValue(delay);
        m_spinSubDelay->blockSignals(false);
    }
}

void ControlPanelF7::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Escape) {
        hide();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}
