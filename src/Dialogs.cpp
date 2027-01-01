#include "Dialogs.h"
#include "MpvController.h"
#include "SubtitleFetcher.h"
#include "Theme.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QHeaderView>
#include <QFileDialog>
#include <QFileInfo>
#include <QStandardPaths>
#include <QProcess>
#include <QMessageBox>
#include <QDateTime>
#include <QInputDialog>
#include <QKeyEvent>
#include <QPainter>
#include <QDirIterator>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QUuid>
#include <QSettings>
#include <algorithm>

// 1. Go To Time Dialog
GoToTimeDialog::GoToTimeDialog(double currentTime, double duration, QWidget *parent)
    : QDialog(parent), m_duration(duration)
{
    setWindowTitle("Go To Time (Jump)");
    resize(320, 130);
    setStyleSheet(PetPlayerTheme::STYLESHEET);

    auto *layout = new QVBoxLayout(this);
    auto *timeLayout = new QHBoxLayout();

    int curSec = static_cast<int>(currentTime);
    int maxH = m_duration > 0 ? std::max(99, static_cast<int>(m_duration) / 3600) : 99;

    m_spinH = new QSpinBox(this);
    m_spinH->setRange(0, maxH);
    m_spinH->setValue(curSec / 3600);
    m_spinH->setPrefix("H: ");

    m_spinM = new QSpinBox(this);
    m_spinM->setRange(0, 59);
    m_spinM->setValue((curSec % 3600) / 60);
    m_spinM->setPrefix("M: ");

    m_spinS = new QSpinBox(this);
    m_spinS->setRange(0, 59);
    m_spinS->setValue(curSec % 60);
    m_spinS->setPrefix("S: ");

    timeLayout->addWidget(m_spinH);
    timeLayout->addWidget(m_spinM);
    timeLayout->addWidget(m_spinS);
    layout->addLayout(timeLayout);

    auto *btnLayout = new QHBoxLayout();
    auto *btnJump = new QPushButton("Jump", this);
    auto *btnCancel = new QPushButton("Cancel", this);
    btnJump->setDefault(true);
    btnLayout->addWidget(btnJump);
    btnLayout->addWidget(btnCancel);
    layout->addLayout(btnLayout);

    connect(btnJump, &QPushButton::clicked, this, &GoToTimeDialog::onJump);
    connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
}

void GoToTimeDialog::onJump() {
    double sec = m_spinH->value() * 3600 + m_spinM->value() * 60 + m_spinS->value();
    if (m_duration > 0.0) {
        sec = std::clamp(sec, 0.0, m_duration);
    }
    emit timeEntered(sec);
    accept();
}

// 2. Open URL Dialog
OpenUrlDialog::OpenUrlDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("Open URL / Network Stream / M3U Playlist");
    resize(520, 120);
    setStyleSheet(PetPlayerTheme::STYLESHEET);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(new QLabel("Enter media stream URL or M3U/M3U8 IPTV Playlist URL:", this));

    m_editUrl = new QLineEdit(this);
    m_editUrl->setPlaceholderText("https://... (e.g. .m3u8 IPTV playlist or direct stream)");
    layout->addWidget(m_editUrl);

    auto *btnLayout = new QHBoxLayout();
    auto *btnOpen = new QPushButton("Open", this);
    auto *btnCancel = new QPushButton("Cancel", this);
    btnOpen->setDefault(true);
    btnLayout->addWidget(btnOpen);
    btnLayout->addWidget(btnCancel);
    layout->addLayout(btnLayout);

    connect(btnOpen, &QPushButton::clicked, this, &OpenUrlDialog::onOpen);
    connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
}

void OpenUrlDialog::onOpen() {
    QString url = m_editUrl->text().trimmed();
    if (!url.isEmpty()) {
        emit urlEntered(url);
        accept();
    }
}

// 3. Codec & Media Information Dialog
CodecInfoDialog::CodecInfoDialog(const QString &filePath, double duration, MpvController *mpv, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Media & Codec Information (Ctrl+F1)");
    resize(580, 440);
    setStyleSheet(PetPlayerTheme::STYLESHEET);
    setModal(false);
    setWindowModality(Qt::NonModal);

    auto *layout = new QVBoxLayout(this);
    auto *text = new QTextEdit(this);
    text->setReadOnly(true);
    text->setFont(QFont("Monospace", 10));

    QFileInfo fi(filePath);
    QString info;
    info += "[ File Information ]\n";
    info += QString("File Name:     %1\n").arg(fi.fileName());
    info += QString("Full Path:     %1\n").arg(fi.absoluteFilePath());
    info += QString("File Size:     %1 MB\n").arg(fi.size() / (1024.0 * 1024.0), 0, 'f', 2);
    info += QString("Duration:      %1\n\n").arg(PetPlayerTheme::formatTime(duration));

    info += "[ Engine & Playback ]\n";
    QString mpvVer = mpv ? mpv->getPropertyString("mpv-version") : "2.0";
    info += QString("Core Engine:   %1 (Native C++20)\n").arg(mpvVer.isEmpty() ? "libmpv 2.0" : mpvVer);
    if (mpv) {
        QString curVo = mpv->getPropertyString("current-vo");
        QString curHwdec = mpv->getPropertyString("hwdec-current");
        info += QString("Video Driver:  vo=%1, hwdec=%2\n")
            .arg(curVo.isEmpty() ? "gpu" : curVo)
            .arg(curHwdec.isEmpty() ? "no (software)" : curHwdec);

        int vw = static_cast<int>(mpv->getPropertyInt("video-params/w"));
        int vh = static_cast<int>(mpv->getPropertyInt("video-params/h"));
        double fps = mpv->getPropertyDouble("container-fps");
        if (fps <= 0.0) fps = mpv->getPropertyDouble("estimated-vf-fps");
        info += QString("Resolution:    %1 x %2\n").arg(vw).arg(vh);
        info += QString("Frame Rate:    %1 fps\n").arg(fps > 0 ? QString::number(fps, 'f', 2) : "Unknown");

        QString vcodec = mpv->getPropertyString("video-codec");
        double vbitrate = mpv->getPropertyDouble("video-bitrate");
        info += QString("Video Codec:   %1 %2\n")
            .arg(vcodec.isEmpty() ? "None / Passthrough" : vcodec)
            .arg(vbitrate > 0 ? QString("(Bitrate: %1 kbps)").arg(vbitrate / 1000.0, 0, 'f', 1) : "");

        QString acodec = mpv->getPropertyString("audio-codec");
        double abitrate = mpv->getPropertyDouble("audio-bitrate");
        info += QString("Audio Codec:   %1 %2\n\n")
            .arg(acodec.isEmpty() ? "None" : acodec)
            .arg(abitrate > 0 ? QString("(Bitrate: %1 kbps)").arg(abitrate / 1000.0, 0, 'f', 1) : "");
    }

    info += "[ Streams & Tracks ]\n";
    if (mpv) {
        auto tracks = mpv->getTracks();
        for (const auto &t : tracks) {
            info += QString(" - #%1 [%2] %3 (lang: %4, codec: %5) %6\n")
                .arg(t.id)
                .arg(t.type)
                .arg(t.title.isEmpty() ? "Track" : t.title)
                .arg(t.lang.isEmpty() ? "und" : t.lang)
                .arg(t.codec)
                .arg(t.isSelected ? "[SELECTED]" : "");
        }
    }

    text->setPlainText(info);
    layout->addWidget(text);

    auto *btnClose = new QPushButton("Close", this);
    connect(btnClose, &QPushButton::clicked, this, &QDialog::accept);
    layout->addWidget(btnClose, 0, Qt::AlignRight);
}

// 4. Bookmark Dialog (H)
BookmarkDialog::BookmarkDialog(MpvController *mpv, QWidget *parent)
    : QDialog(parent), m_mpv(mpv)
{
    setWindowTitle("Bookmark Manager (H)");
    resize(640, 380);
    setStyleSheet(PetPlayerTheme::STYLESHEET);
    setModal(false);
    setWindowModality(Qt::NonModal);

    auto *layout = new QVBoxLayout(this);

    auto *topRow = new QHBoxLayout();
    m_chkCurrentOnly = new QCheckBox("Show bookmarks for current file only", this);
    m_chkCurrentOnly->setChecked(true);
    connect(m_chkCurrentOnly, &QCheckBox::toggled, this, &BookmarkDialog::refreshTable);
    topRow->addWidget(m_chkCurrentOnly);
    topRow->addStretch();
    layout->addLayout(topRow);

    m_table = new QTableWidget(this);
    m_table->setColumnCount(4);
    m_table->setHorizontalHeaderLabels({"#", "Time", "Title", "File"});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    layout->addWidget(m_table);

    auto *btnLayout = new QHBoxLayout();
    auto *btnAdd = new QPushButton("Add Bookmark (P)", this);
    auto *btnDelete = new QPushButton("Delete", this);
    auto *btnJump = new QPushButton("Jump to Selected", this);
    auto *btnExport = new QPushButton("Export .PBF", this);
    auto *btnImport = new QPushButton("Import .PBF", this);
    auto *btnClose = new QPushButton("Close", this);

    btnLayout->addWidget(btnAdd);
    btnLayout->addWidget(btnDelete);
    btnLayout->addWidget(btnJump);
    btnLayout->addWidget(btnExport);
    btnLayout->addWidget(btnImport);
    btnLayout->addStretch();
    btnLayout->addWidget(btnClose);
    layout->addLayout(btnLayout);

    connect(btnAdd, &QPushButton::clicked, this, &BookmarkDialog::onAdd);
    connect(btnDelete, &QPushButton::clicked, this, &BookmarkDialog::onDelete);
    connect(btnJump, &QPushButton::clicked, this, &BookmarkDialog::onJump);
    connect(btnExport, &QPushButton::clicked, this, &BookmarkDialog::onExport);
    connect(btnImport, &QPushButton::clicked, this, &BookmarkDialog::onImport);
    connect(btnClose, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_table, &QTableWidget::cellDoubleClicked, [this](int, int) { onJump(); });

    if (m_mpv) {
        connect(m_mpv, &MpvController::bookmarksChanged, this, &BookmarkDialog::refreshTable);
    }

    refreshTable();
}

void BookmarkDialog::refreshTable() {
    m_table->setRowCount(0);
    m_displayedIndices.clear();
    if (!m_mpv) return;
    const auto &bms = m_mpv->getBookmarks();
    QString curFile = m_mpv->getCurrentFile();
    bool filterCurrent = m_chkCurrentOnly && m_chkCurrentOnly->isChecked() && !curFile.isEmpty();

    for (int i = 0; i < bms.size(); ++i) {
        if (filterCurrent) {
            QString bCanon = QFileInfo(bms[i].filePath).canonicalFilePath();
            QString cCanon = QFileInfo(curFile).canonicalFilePath();
            if (bCanon.isEmpty()) bCanon = bms[i].filePath;
            if (cCanon.isEmpty()) cCanon = curFile;
            if (bCanon != cCanon) continue;
        }

        m_displayedIndices.append(i);
        int r = m_table->rowCount();
        m_table->insertRow(r);
        m_table->setItem(r, 0, new QTableWidgetItem(QString::number(r + 1)));
        m_table->setItem(r, 1, new QTableWidgetItem(PetPlayerTheme::formatTime(bms[i].time)));
        m_table->setItem(r, 2, new QTableWidgetItem(bms[i].title));
        m_table->setItem(r, 3, new QTableWidgetItem(QFileInfo(bms[i].filePath).fileName()));
    }
}

void BookmarkDialog::onAdd() {
    if (m_mpv) {
        m_mpv->addBookmark();
    }
}

void BookmarkDialog::onDelete() {
    int r = m_table->currentRow();
    if (r >= 0 && r < m_displayedIndices.size() && m_mpv) {
        int globalIdx = m_displayedIndices[r];
        m_mpv->removeBookmark(globalIdx);
    }
}

void BookmarkDialog::onJump() {
    int r = m_table->currentRow();
    if (r >= 0 && r < m_displayedIndices.size() && m_mpv) {
        int globalIdx = m_displayedIndices[r];
        const auto &bms = m_mpv->getBookmarks();
        if (globalIdx >= 0 && globalIdx < bms.size()) {
            const auto &bm = bms[globalIdx];
            if (!bm.filePath.isEmpty() && bm.filePath != m_mpv->getCurrentFile()) {
                m_mpv->setPendingSeek(bm.time);
                m_mpv->loadFile(bm.filePath);
            } else {
                m_mpv->seekBookmark(globalIdx);
            }
        }
    }
}

void BookmarkDialog::onExport() {
    QString path = QFileDialog::getSaveFileName(this, "Export Bookmarks (.pbf)", "", "Pet Player Bookmarks (*.pbf)");
    if (!path.isEmpty() && m_mpv) {
        m_mpv->exportBookmarksPbf(path);
    }
}

void BookmarkDialog::onImport() {
    QString path = QFileDialog::getOpenFileName(this, "Import Bookmarks (.pbf)", "", "Pet Player Bookmarks (*.pbf)");
    if (!path.isEmpty() && m_mpv) {
        m_mpv->importBookmarksPbf(path);
        refreshTable();
    }
}

// 5. Subtitle Explorer Dialog
SubtitleExplorerDialog::SubtitleExplorerDialog(MpvController *mpv, QWidget *parent)
    : QDialog(parent), m_mpv(mpv)
{
    setWindowTitle("Subtitle Explorer & Editor (Alt+E)");
    resize(700, 450);
    setStyleSheet(PetPlayerTheme::STYLESHEET);

    auto *layout = new QVBoxLayout(this);

    auto *topLayout = new QHBoxLayout();
    topLayout->addWidget(new QLabel("Search Subtitles:"));
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText("Filter dialogue...");
    topLayout->addWidget(m_searchEdit);

    auto *btnOpen = new QPushButton("Open Subtitle...", this);
    topLayout->addWidget(btnOpen);
    layout->addLayout(topLayout);

    m_table = new QTableWidget(this);
    m_table->setColumnCount(3);
    m_table->setHorizontalHeaderLabels({"Start Time", "End Time", "Subtitle Text"});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    connect(m_table, &QTableWidget::cellChanged, this, [this](int row, int col) {
        if (col == 2 && row >= 0 && row < m_table->rowCount()) {
            auto *item = m_table->item(row, 0);
            if (item) {
                double startTime = item->data(Qt::UserRole).toDouble();
                for (auto &cue : m_cues) {
                    if (std::abs(cue.start - startTime) < 0.001) {
                        cue.text = m_table->item(row, col)->text();
                        break;
                    }
                }
            }
        }
    });
    layout->addWidget(m_table);

    auto *btnLayout = new QHBoxLayout();
    auto *btnShift = new QPushButton("Shift Sync (+/-)", this);
    auto *btnSave = new QPushButton("Save Subtitle...", this);
    auto *btnClose = new QPushButton("Close", this);

    btnLayout->addWidget(btnShift);
    btnLayout->addWidget(btnSave);
    btnLayout->addStretch();
    btnLayout->addWidget(btnClose);
    layout->addLayout(btnLayout);

    connect(m_searchEdit, &QLineEdit::textChanged, this, &SubtitleExplorerDialog::onSearchTextChanged);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, &SubtitleExplorerDialog::onItemDoubleClicked);
    connect(btnShift, &QPushButton::clicked, this, &SubtitleExplorerDialog::onShiftSync);
    connect(btnSave, &QPushButton::clicked, this, &SubtitleExplorerDialog::onSaveSub);
    connect(btnClose, &QPushButton::clicked, this, &QDialog::accept);

    connect(btnOpen, &QPushButton::clicked, [this]() {
        QString f = QFileDialog::getOpenFileName(this, "Open Subtitle File", "", "Subtitles (*.srt *.ass *.ssa *.vtt *.sub);;All Files (*.*)");
        if (!f.isEmpty()) parseSubFile(f);
    });

    if (m_mpv) {
        QString cur = m_mpv->getCurrentFile();
        QFileInfo fi(cur);
        QString base = fi.path() + "/" + fi.completeBaseName();
        QStringList candidates = {base + ".srt", base + ".vtt", base + ".ass"};
        for (const auto &c : candidates) {
            if (QFile::exists(c)) {
                parseSubFile(c);
                break;
            }
        }
    }
}

void SubtitleExplorerDialog::parseSubFile(const QString &path) {
    m_loadedPath = path;
    m_cues.clear();
    QFile file(path);
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&file);
        double s = 0.0, e = 0.0;
        bool hasCue = false;
        QString txt;

        auto parseSrtVttTime = [](const QString &tStr) -> double {
            QString clean = tStr.trimmed().replace(',', '.');
            QStringList parts = clean.split(':');
            if (parts.size() == 3) {
                return parts[0].toDouble() * 3600 + parts[1].toDouble() * 60 + parts[2].toDouble();
            } else if (parts.size() == 2) {
                return parts[0].toDouble() * 60 + parts[1].toDouble();
            }
            return 0.0;
        };

        auto parseAssTime = [](const QString &tStr) -> double {
            QString clean = tStr.trimmed();
            QStringList parts = clean.split(':');
            if (parts.size() == 3) {
                return parts[0].toDouble() * 3600 + parts[1].toDouble() * 60 + parts[2].toDouble();
            }
            return 0.0;
        };

        while (!in.atEnd()) {
            QString line = in.readLine();
            QString trimmed = line.trimmed();

            // Check for ASS/SSA Dialogue lines
            if (trimmed.startsWith("Dialogue:", Qt::CaseInsensitive)) {
                QString rest = trimmed.section(':', 1).trimmed();
                QStringList parts = rest.split(',');
                if (parts.size() >= 9) {
                    double startTime = parseAssTime(parts[1]);
                    double endTime = parseAssTime(parts[2]);
                    int ninthCommaIdx = -1;
                    int commaCount = 0;
                    for (int i = 0; i < rest.length(); ++i) {
                        if (rest[i] == ',') {
                            commaCount++;
                            if (commaCount == 9) {
                                ninthCommaIdx = i;
                                break;
                            }
                        }
                    }
                    QString cueTxt = (ninthCommaIdx != -1) ? rest.mid(ninthCommaIdx + 1) : parts.mid(9).join(',');
                    cueTxt.remove(QRegularExpression("\\{[^\\}]*\\}"));
                    cueTxt.replace("\\N", " ");
                    cueTxt.replace("\\n", " ");
                    cueTxt = cueTxt.trimmed();
                    if (!cueTxt.isEmpty()) {
                        m_cues.append({startTime, endTime, cueTxt});
                    }
                }
                continue;
            }

            // Check for SRT / WebVTT "-->"
            if (line.contains("-->")) {
                if (hasCue && !txt.isEmpty()) {
                    m_cues.append({s, e, txt});
                    txt.clear();
                }
                QStringList times = line.split("-->");
                if (times.size() == 2) {
                    s = parseSrtVttTime(times[0].trimmed().section(' ', 0, 0));
                    e = parseSrtVttTime(times[1].trimmed().section(' ', 0, 0));
                    hasCue = true;
                }
            } else if (!trimmed.isEmpty() && hasCue) {
                if (trimmed.startsWith("NOTE", Qt::CaseInsensitive)) continue;
                txt += (txt.isEmpty() ? "" : " ") + trimmed;
            } else if (trimmed.isEmpty() && hasCue && !txt.isEmpty()) {
                m_cues.append({s, e, txt});
                txt.clear();
                hasCue = false;
                s = e = 0.0;
            }
        }
        if (hasCue && !txt.isEmpty()) {
            m_cues.append({s, e, txt});
        }
    }
    onSearchTextChanged("");
}

void SubtitleExplorerDialog::onSearchTextChanged(const QString &text) {
    m_table->blockSignals(true);
    m_table->setRowCount(0);
    QString filter = text.toLower();
    for (int i = 0; i < m_cues.size(); ++i) {
        const auto &cue = m_cues[i];
        if (filter.isEmpty() || cue.text.toLower().contains(filter)) {
            int r = m_table->rowCount();
            m_table->insertRow(r);

            auto *itStart = new QTableWidgetItem(PetPlayerTheme::formatTime(cue.start));
            itStart->setData(Qt::UserRole, cue.start);
            itStart->setFlags(itStart->flags() & ~Qt::ItemIsEditable);
            m_table->setItem(r, 0, itStart);

            auto *itEnd = new QTableWidgetItem(PetPlayerTheme::formatTime(cue.end));
            itEnd->setFlags(itEnd->flags() & ~Qt::ItemIsEditable);
            m_table->setItem(r, 1, itEnd);

            m_table->setItem(r, 2, new QTableWidgetItem(cue.text));
        }
    }
    m_table->blockSignals(false);
}

void SubtitleExplorerDialog::onItemDoubleClicked(int row, int) {
    auto *item = m_table->item(row, 0);
    if (item && m_mpv) {
        double startTime = item->data(Qt::UserRole).toDouble();
        m_mpv->seek(startTime, false);
    }
}

void SubtitleExplorerDialog::onShiftSync() {
    bool ok;
    double delta = QInputDialog::getDouble(this, "Shift Subtitle Sync", "Shift all subtitles by seconds (+/-):", 0.0, -100.0, 100.0, 2, &ok);
    if (ok) {
        for (auto &cue : m_cues) {
            cue.start = std::max(0.0, cue.start + delta);
            cue.end = std::max(0.0, cue.end + delta);
        }
        if (m_mpv) {
            m_mpv->setSubDelay(m_mpv->getSubDelay() + delta);
        }
        onSearchTextChanged(m_searchEdit->text());
    }
}

void SubtitleExplorerDialog::onSaveSub() {
    QString ext = QFileInfo(m_loadedPath).suffix().toLower();
    QString filter = "SRT Subtitles (*.srt);;All Files (*.*)";
    if (ext == "ass") filter = "ASS Subtitles (*.ass);;SRT Subtitles (*.srt);;All Files (*.*)";
    else if (ext == "vtt") filter = "WebVTT Subtitles (*.vtt);;SRT Subtitles (*.srt);;All Files (*.*)";

    QString savePath = QFileDialog::getSaveFileName(this, "Save Subtitles", m_loadedPath, filter);
    if (savePath.isEmpty()) return;

    QFile file(savePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return;
    QTextStream out(&file);

    auto fmtSrtTime = [](double s) -> QString {
        int ms = static_cast<int>(s * 1000) % 1000;
        int sec = static_cast<int>(s) % 60;
        int min = (static_cast<int>(s) / 60) % 60;
        int hr = static_cast<int>(s) / 3600;
        return QString("%1:%2:%3,%4")
            .arg(hr, 2, 10, QChar('0'))
            .arg(min, 2, 10, QChar('0'))
            .arg(sec, 2, 10, QChar('0'))
            .arg(ms, 3, 10, QChar('0'));
    };

    auto fmtVttTime = [](double s) -> QString {
        int ms = static_cast<int>(s * 1000) % 1000;
        int sec = static_cast<int>(s) % 60;
        int min = (static_cast<int>(s) / 60) % 60;
        int hr = static_cast<int>(s) / 3600;
        return QString("%1:%2:%3.%4")
            .arg(hr, 2, 10, QChar('0'))
            .arg(min, 2, 10, QChar('0'))
            .arg(sec, 2, 10, QChar('0'))
            .arg(ms, 3, 10, QChar('0'));
    };

    auto fmtAssTime = [](double s) -> QString {
        int cs = static_cast<int>(s * 100) % 100;
        int sec = static_cast<int>(s) % 60;
        int min = (static_cast<int>(s) / 60) % 60;
        int hr = static_cast<int>(s) / 3600;
        return QString("%1:%2:%3.%4")
            .arg(hr)
            .arg(min, 2, 10, QChar('0'))
            .arg(sec, 2, 10, QChar('0'))
            .arg(cs, 2, 10, QChar('0'));
    };

    if (savePath.endsWith(".vtt", Qt::CaseInsensitive)) {
        out << "WEBVTT\n\n";
        for (int i = 0; i < m_cues.size(); ++i) {
            out << (i + 1) << "\n";
            out << fmtVttTime(m_cues[i].start) << " --> " << fmtVttTime(m_cues[i].end) << "\n";
            out << m_cues[i].text << "\n\n";
        }
    } else if (savePath.endsWith(".ass", Qt::CaseInsensitive) || savePath.endsWith(".ssa", Qt::CaseInsensitive)) {
        out << "[Script Info]\nTitle: Pet Player Export\nScriptType: v4.00+\n[Events]\nFormat: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text\n";
        for (int i = 0; i < m_cues.size(); ++i) {
            out << QString("Dialogue: 0,%1,%2,Default,,0,0,0,,%3\n")
                .arg(fmtAssTime(m_cues[i].start))
                .arg(fmtAssTime(m_cues[i].end))
                .arg(m_cues[i].text);
        }
    } else {
        // Default SRT
        for (int i = 0; i < m_cues.size(); ++i) {
            out << (i + 1) << "\n";
            out << fmtSrtTime(m_cues[i].start) << " --> " << fmtSrtTime(m_cues[i].end) << "\n";
            out << m_cues[i].text << "\n\n";
        }
    }
}

// 6. Subtitle Search & Download Dialog (Multi-Provider: SubDL, Wyzie, YTS, Shooter, Local)
OpenSubtitlesDialog::OpenSubtitlesDialog(MpvController *mpv, QWidget *parent)
    : QDialog(parent), m_mpv(mpv)
{
    setWindowTitle("Online Subtitle Search & Downloader (SubDL / Wyzie / YTS)");
    resize(760, 480);
    setStyleSheet(PetPlayerTheme::STYLESHEET);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(8);

    // Row 1: Search Query + Provider + Language + Search Button
    auto *topLayout = new QHBoxLayout();
    topLayout->addWidget(new QLabel("Title / Query:"));
    m_queryEdit = new QLineEdit(this);
    if (m_mpv) {
        QFileInfo fi(m_mpv->getCurrentFile());
        m_queryEdit->setText(fi.completeBaseName());
    }
    topLayout->addWidget(m_queryEdit, 2);

    m_providerCombo = new QComboBox(this);
    m_providerCombo->addItem("All Providers", "all");
    m_providerCombo->addItem("SubDL", "subdl");
    m_providerCombo->addItem("Wyzie Subs", "wyzie");
    m_providerCombo->addItem("YTS Subtitles (High Speed)", "yts");
    m_providerCombo->addItem("Shooter (Hash Match)", "shooter");
    m_providerCombo->addItem("Local Folder / Subs", "local");
    topLayout->addWidget(m_providerCombo);

    m_langCombo = new QComboBox(this);
    m_langCombo->addItem("All Languages", "all");
    m_langCombo->addItem("English", "English");
    m_langCombo->addItem("Spanish", "Spanish");
    m_langCombo->addItem("French", "French");
    m_langCombo->addItem("German", "German");
    m_langCombo->addItem("Italian", "Italian");
    m_langCombo->addItem("Portuguese", "Portuguese");
    m_langCombo->addItem("Russian", "Russian");
    m_langCombo->addItem("Chinese", "Chinese");
    m_langCombo->addItem("Japanese", "Japanese");
    m_langCombo->addItem("Korean", "Korean");
    m_langCombo->addItem("Arabic", "Arabic");
    m_langCombo->addItem("Bengali", "Bengali");
    m_langCombo->addItem("Hindi", "Hindi");
    m_langCombo->addItem("Thai", "Thai");
    m_langCombo->addItem("Vietnamese", "Vietnamese");
    m_langCombo->addItem("Indonesian", "Indonesian");
    m_langCombo->addItem("Turkish", "Turkish");
    topLayout->addWidget(m_langCombo);

    m_btnSearch = new QPushButton("Search", this);
    m_btnSearch->setStyleSheet("QPushButton { font-weight: bold; background-color: #0078d7; color: white; }");
    topLayout->addWidget(m_btnSearch);

    m_btnCancel = new QPushButton("Cancel", this);
    m_btnCancel->setEnabled(false);
    topLayout->addWidget(m_btnCancel);

    m_scanLocalBtn = new QPushButton("Scan Local", this);
    topLayout->addWidget(m_scanLocalBtn);
    layout->addLayout(topLayout);

    // Row 2: Subtitle Table
    m_table = new QTableWidget(this);
    m_table->setColumnCount(5);
    m_table->setHorizontalHeaderLabels({"Subtitle Title / Release", "Language", "Provider", "Rating / Size", "Format"});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    layout->addWidget(m_table);

    // Row 3: Progress Bar
    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 0);
    m_progress->setVisible(false);
    layout->addWidget(m_progress);

    // Row 4: Status Label
    m_statusLabel = new QLabel("Ready.", this);
    m_statusLabel->setStyleSheet("color: #aaaaaa;");
    layout->addWidget(m_statusLabel);

    // Row 5: Bottom Buttons
    auto *bottomLayout = new QHBoxLayout();
    m_btnDownload = new QPushButton("Download && Attach Subtitle", this);
    m_btnDownload->setStyleSheet("QPushButton { font-weight: bold; }");
    auto *btnClose = new QPushButton("Close", this);
    bottomLayout->addWidget(m_btnDownload);
    bottomLayout->addStretch();
    bottomLayout->addWidget(btnClose);
    layout->addLayout(bottomLayout);

    m_fetcher = new SubtitleFetcher(this);
    auto lastWarnings = std::make_shared<QStringList>();
    connect(m_fetcher, &SubtitleFetcher::searchWarnings, this, [this, lastWarnings](uint64_t runId, const QStringList &warnings) {
        if (runId != m_searchRunId) return;
        *lastWarnings = warnings;
    });
    connect(m_fetcher, &SubtitleFetcher::searchFinished, this, [this, lastWarnings](uint64_t runId, const QList<SubtitleResult> &results) {
        if (runId != m_searchRunId) return;
        m_progress->setVisible(false);
        m_btnSearch->setEnabled(true);
        m_btnCancel->setEnabled(false);

        m_table->setRowCount(0);
        for (const auto &res : results) {
            int r = m_table->rowCount();
            m_table->insertRow(r);
            auto *itTitle = new QTableWidgetItem(res.title);
            itTitle->setData(Qt::UserRole, res.id);
            m_table->setItem(r, 0, itTitle);
            m_table->setItem(r, 1, new QTableWidgetItem(res.lang));
            m_table->setItem(r, 2, new QTableWidgetItem(res.provider));
            m_table->setItem(r, 3, new QTableWidgetItem(res.rating));
            m_table->setItem(r, 4, new QTableWidgetItem(res.format));
        }
        QString status = QString("Search complete. %1 subtitle(s) found.").arg(results.size());
        if (!lastWarnings->isEmpty()) {
            status += " (" + lastWarnings->join(" | ") + ")";
        }
        lastWarnings->clear();
        m_statusLabel->setText(status);
    });

    connect(m_fetcher, &SubtitleFetcher::downloadFinished, this, [this](uint64_t runId, bool success, const QString &path, const QString &error) {
        if (runId != m_downloadRunId) return;
        m_progress->setVisible(false);
        m_btnDownload->setEnabled(true);
        m_btnCancel->setEnabled(false);

        if (success && !path.isEmpty() && QFile::exists(path)) {
            m_mpv->loadExternalSub(path);
            m_mpv->showOsdMessage(QString("Loaded Subtitle: %1").arg(QFileInfo(path).fileName()));
            accept();
            return;
        }
        const QString msg = error.isEmpty()
            ? "Could not download or extract the chosen subtitle. Please try another provider or mirror."
            : error;
        m_statusLabel->setText("Failed to download or extract the selected subtitle.");
        QMessageBox::warning(this, "Download Failed", msg);
    });

    connect(m_queryEdit, &QLineEdit::returnPressed, this, &OpenSubtitlesDialog::onSearch);
    connect(m_btnSearch, &QPushButton::clicked, this, &OpenSubtitlesDialog::onSearch);
    connect(m_btnCancel, &QPushButton::clicked, this, [this]() {
        if (m_fetcher) m_fetcher->cancel();
        m_progress->setVisible(false);
        m_btnSearch->setEnabled(true);
        m_btnDownload->setEnabled(true);
        m_btnCancel->setEnabled(false);
        m_statusLabel->setText("Cancelled by user.");
    });
    connect(m_scanLocalBtn, &QPushButton::clicked, this, &OpenSubtitlesDialog::onScanLocal);
    connect(m_btnDownload, &QPushButton::clicked, this, &OpenSubtitlesDialog::onDownload);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, &OpenSubtitlesDialog::onTableDoubleClicked);
    connect(btnClose, &QPushButton::clicked, this, &QDialog::accept);

    onScanLocal();
}

OpenSubtitlesDialog::~OpenSubtitlesDialog() {
    if (m_fetcher) m_fetcher->cancel();
}

void OpenSubtitlesDialog::onScanLocal() {
    m_table->setRowCount(0);
    if (!m_mpv) return;
    QString curFile = m_mpv->getCurrentFile();
    if (curFile.isEmpty()) {
        m_statusLabel->setText("No file currently loaded.");
        return;
    }

    const auto localSubs = SubtitleFetcher::scanLocalFolder(curFile);
    for (const auto &res : localSubs) {
        int r = m_table->rowCount();
        m_table->insertRow(r);
        auto *itName = new QTableWidgetItem(res.title);
        itName->setData(Qt::UserRole, res.id);
        m_table->setItem(r, 0, itName);
        m_table->setItem(r, 1, new QTableWidgetItem(res.lang));
        m_table->setItem(r, 2, new QTableWidgetItem(res.provider));
        m_table->setItem(r, 3, new QTableWidgetItem(res.rating));
        m_table->setItem(r, 4, new QTableWidgetItem(res.format));
    }
    m_statusLabel->setText(QString("Found %1 local subtitle file(s).").arg(m_table->rowCount()));
}

void OpenSubtitlesDialog::onSearch() {
    if (!m_fetcher) return;

    QString q = m_queryEdit->text().trimmed();
    QString prov = m_providerCombo->currentData().toString();
    QString lang = m_langCombo->currentData().toString();
    QString curFile = m_mpv ? m_mpv->getCurrentFile() : QString();

    QSettings s("PetPlayerLinux", "PetPlayer");
    QString subdlKey = s.value("subtitles/subdlApiKey", "").toString();
    QString wyzieKey = s.value("subtitles/wyzieApiKey", "").toString();

    m_progress->setVisible(true);
    m_statusLabel->setText("Searching subtitle providers (SubDL, Wyzie, YTS, Shooter, Local)...");
    m_btnSearch->setEnabled(false);
    m_btnCancel->setEnabled(true);

    m_searchRunId = m_fetcher->search(q, prov, lang, curFile, subdlKey, wyzieKey);
}

void OpenSubtitlesDialog::onTableDoubleClicked(int, int) {
    onDownload();
}

void OpenSubtitlesDialog::onDownload() {
    int r = m_table->currentRow();
    if (r < 0) {
        QMessageBox::information(this, "No Selection", "Please select a subtitle from the list first.");
        return;
    }

    auto *item = m_table->item(r, 0);
    if (!item || !m_mpv || !m_fetcher) return;

    QString target = item->data(Qt::UserRole).toString();
    if (target.isEmpty()) return;

    if (target.startsWith("local:")) {
        QString path = target.mid(6);
        if (QFile::exists(path)) {
            m_mpv->loadExternalSub(path);
            m_mpv->showOsdMessage(QString("Loaded Subtitle: %1").arg(QFileInfo(path).fileName()));
            accept();
            return;
        }
    }

    QSettings s("PetPlayerLinux", "PetPlayer");
    QString subdlKey = s.value("subtitles/subdlApiKey", "").toString();
    QString wyzieKey = s.value("subtitles/wyzieApiKey", "").toString();

    QString outDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + "/petplayer_subs";
    QDir().mkpath(outDir);

    m_progress->setVisible(true);
    m_statusLabel->setText("Downloading and extracting subtitle package...");
    m_btnDownload->setEnabled(false);
    m_btnCancel->setEnabled(true);

    m_downloadRunId = m_fetcher->download(target, outDir, subdlKey, wyzieKey);
}

// 7. Whisper Subtitle Generation Dialog
WhisperSubtitlesDialog::WhisperSubtitlesDialog(MpvController *mpv, QWidget *parent)
    : QDialog(parent), m_mpv(mpv)
{
    setWindowTitle("AI Speech-to-Text Subtitle Generator (Whisper)");
    resize(520, 280);
    setStyleSheet(PetPlayerTheme::STYLESHEET);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(new QLabel("Generate accurate offline subtitles directly from the audio stream using Whisper AI:", this));

    auto *form = new QGridLayout();
    form->addWidget(new QLabel("Whisper Engine / Model:", this), 0, 0);
    m_modelCombo = new QComboBox(this);
    m_modelCombo->addItems({"tiny", "base", "small", "medium"});
    m_modelCombo->setCurrentText("base");
    form->addWidget(m_modelCombo, 0, 1);

    form->addWidget(new QLabel("Spoken Language:", this), 1, 0);
    m_langCombo = new QComboBox(this);
    m_langCombo->addItems({"auto", "en", "es", "fr", "de", "ja", "ko", "zh", "ru"});
    form->addWidget(m_langCombo, 1, 1);
    layout->addLayout(form);

    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 100);
    m_progress->setValue(0);
    layout->addWidget(m_progress);

    m_statusLabel = new QLabel(this);
    m_statusLabel->setWordWrap(true);
    layout->addWidget(m_statusLabel);

    auto *btnLayout = new QHBoxLayout();
    m_startBtn = new QPushButton("Start Transcription", this);
    m_cancelBtn = new QPushButton("Cancel", this);
    m_cancelBtn->setEnabled(false);
    auto *btnCancel = new QPushButton("Close", this);
    btnLayout->addWidget(m_startBtn);
    btnLayout->addWidget(m_cancelBtn);
    btnLayout->addStretch();
    btnLayout->addWidget(btnCancel);
    layout->addLayout(btnLayout);

    connect(m_startBtn, &QPushButton::clicked, this, &WhisperSubtitlesDialog::onStartTranscribe);
    connect(m_cancelBtn, &QPushButton::clicked, [this]() {
        m_cancelled = true;
        if (m_activeProc) {
            m_activeProc->kill();
            m_activeProc = nullptr;
        }
        m_startBtn->setEnabled(true);
        m_cancelBtn->setEnabled(false);
        m_statusLabel->setText("Transcription cancelled by user.");
        m_progress->setValue(0);
    });
    connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);

    checkWhisperAvailable();
}

WhisperSubtitlesDialog::~WhisperSubtitlesDialog() {
    if (m_activeProc) {
        m_activeProc->disconnect();
        if (m_activeProc->state() != QProcess::NotRunning) {
            m_activeProc->kill();
            m_activeProc->waitForFinished(200);
        }
    }
}

void WhisperSubtitlesDialog::checkWhisperAvailable() {
    QString whisperBin = QStandardPaths::findExecutable("whisper");
    if (!whisperBin.isEmpty()) {
        m_whisperAvailable = true;
        m_statusLabel->setText(QString("Ready. Whisper executable found at: %1").arg(whisperBin));
        m_startBtn->setEnabled(true);
    } else {
        m_whisperAvailable = false;
        m_statusLabel->setText("<b>Whisper AI is not detected in your PATH.</b><br>"
                               "To enable offline AI subtitle transcription on Linux:<br>"
                               "<code>pip install -U openai-whisper</code><br>"
                               "Once installed, Pet Player will detect it automatically.");
        m_startBtn->setEnabled(false);
    }
}

void WhisperSubtitlesDialog::onStartTranscribe() {
    if (!m_whisperAvailable || !m_mpv) return;
    QString curFile = m_mpv->getCurrentFile();
    if (curFile.isEmpty() || !QFile::exists(curFile)) {
        m_statusLabel->setText("Error: No active media file to transcribe.");
        return;
    }

    auto tempDir = std::make_shared<QTemporaryDir>();
    if (!tempDir->isValid()) {
        m_statusLabel->setText("Error: Could not create temporary working directory.");
        return;
    }

    m_cancelled = false;
    m_startBtn->setEnabled(false);
    m_cancelBtn->setEnabled(true);
    m_statusLabel->setText("Step 1/2: Extracting audio stream via FFmpeg...");
    m_progress->setValue(20);

    QString tempWav = tempDir->filePath("audio_extract.wav");
    QString ffmpegBin = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpegBin.isEmpty()) {
        m_statusLabel->setText("FFmpeg is not installed. Please install ffmpeg to extract audio for Whisper.");
        m_startBtn->setEnabled(true);
        m_cancelBtn->setEnabled(false);
        m_activeProc = nullptr;
        return;
    }
    auto *extractProc = new QProcess(this);
    m_activeProc = extractProc;

    QStringList args = {"-y", "-i", curFile, "-vn", "-acodec", "pcm_s16le", "-ar", "16000", "-ac", "1", tempWav};
    extractProc->start(ffmpegBin, args);

    connect(extractProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), [this, tempDir, tempWav, curFile](int code, QProcess::ExitStatus) {
        if (m_cancelled) return;
        if (code != 0) {
            m_statusLabel->setText("Audio extraction failed.");
            m_startBtn->setEnabled(true);
            m_cancelBtn->setEnabled(false);
            m_activeProc = nullptr;
            return;
        }

        m_statusLabel->setText("Step 2/2: Running Whisper AI model transcription...");
        m_progress->setValue(50);

        auto *whisperProc = new QProcess(this);
        m_activeProc = whisperProc;
        QString model = m_modelCombo->currentText();
        QString lang = m_langCombo->currentText();

        QStringList wArgs = {tempWav, "--model", model, "--output_dir", tempDir->path(), "--output_format", "srt"};
        if (lang != "auto") {
            wArgs << "--language" << lang;
        }
        whisperProc->start("whisper", wArgs);

        connect(whisperProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), [this, tempDir, curFile](int wCode, QProcess::ExitStatus) {
            if (m_cancelled) return;
            m_startBtn->setEnabled(true);
            m_cancelBtn->setEnabled(false);
            m_activeProc = nullptr;
            if (wCode == 0) {
                m_progress->setValue(100);
                QString generatedSrt = tempDir->filePath("audio_extract.srt");
                if (QFile::exists(generatedSrt)) {
                    QString finalSrt = QFileInfo(curFile).path() + "/" + QFileInfo(curFile).completeBaseName() + ".whisper.srt";
                    if (!QFileInfo(QFileInfo(curFile).path()).isWritable()) {
                        QString cacheDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/subtitles";
                        QDir().mkpath(cacheDir);
                        finalSrt = cacheDir + "/" + QFileInfo(curFile).completeBaseName() + ".whisper.srt";
                    }
                    QFile::remove(finalSrt);
                    QFile::copy(generatedSrt, finalSrt);

                    m_statusLabel->setText("Success! Transcription complete. Subtitles loaded.");
                    if (m_mpv) {
                        m_mpv->loadExternalSub(finalSrt);
                        m_mpv->showOsdMessage("Whisper AI Subtitle Attached");
                    }
                } else {
                    m_statusLabel->setText("Transcription finished, but output file was not found.");
                }
            } else {
                m_statusLabel->setText("Whisper transcription process exited with an error.");
            }
        });
    });
}

// 8. Video Recording Dialog (Ctrl+G)
VideoRecordDialog::VideoRecordDialog(MpvController *mpv, QWidget *parent)
    : QDialog(parent), m_mpv(mpv)
{
    setWindowTitle("Video & Stream Recording (Ctrl+G)");
    resize(500, 180);
    setStyleSheet(PetPlayerTheme::STYLESHEET);
    setModal(false);
    setWindowModality(Qt::NonModal);

    auto *layout = new QVBoxLayout(this);

    auto *form = new QGridLayout();
    form->addWidget(new QLabel("Output File:", this), 0, 0);

    auto *pathRow = new QHBoxLayout();
    m_pathEdit = new QLineEdit(this);
    refreshOutputPath();
    pathRow->addWidget(m_pathEdit);

    auto *btnBrowse = new QPushButton("...", this);
    btnBrowse->setFixedWidth(32);
    btnBrowse->setToolTip("Browse output location...");
    connect(btnBrowse, &QPushButton::clicked, this, [this]() {
        QString current = m_pathEdit->text();
        QString filter = "All Files (*.*)";
        int idx = m_formatCombo ? m_formatCombo->currentIndex() : 0;
        if (idx == 0) filter = "MP4 Video (*.mp4)";
        else if (idx == 1) filter = "MKV Video (*.mkv)";
        else if (idx == 2) filter = "GIF Animation (*.gif)";
        else if (idx == 3) filter = "WEBP Animation (*.webp)";
        QString chosen = QFileDialog::getSaveFileName(this, "Select Output File", current, filter);
        if (!chosen.isEmpty()) {
            m_pathEdit->setText(chosen);
        }
    });
    pathRow->addWidget(btnBrowse);
    form->addLayout(pathRow, 0, 1);

    form->addWidget(new QLabel("Container Format:", this), 1, 0);
    m_formatCombo = new QComboBox(this);
    m_formatCombo->addItems({"MP4 (H.264 / AAC)", "MKV (Lossless stream copy)", "Animated GIF", "Animated WEBP"});
    form->addWidget(m_formatCombo, 1, 1);
    layout->addLayout(form);

    connect(m_formatCombo, &QComboBox::currentIndexChanged, [this](int idx) {
        QString path = m_pathEdit->text();
        QString base = path.section('.', 0, -2);
        QString ext = (idx == 0 ? "mp4" : (idx == 1 ? "mkv" : (idx == 2 ? "gif" : "webp")));
        m_pathEdit->setText(base + "." + ext);
    });

    auto *btnLayout = new QHBoxLayout();
    m_recordBtn = new QPushButton("Start Recording", this);
    auto *btnClose = new QPushButton("Close", this);
    btnLayout->addWidget(m_recordBtn);
    btnLayout->addStretch();
    btnLayout->addWidget(btnClose);
    layout->addLayout(btnLayout);

    connect(m_recordBtn, &QPushButton::clicked, this, &VideoRecordDialog::onToggleRecord);
    connect(btnClose, &QPushButton::clicked, this, &QWidget::hide);

    if (m_mpv) {
        connect(m_mpv, &MpvController::recordingStateChanged, this, &VideoRecordDialog::updateUiState);
    }
    updateUiState();
}

void VideoRecordDialog::refreshOutputPath() {
    if (m_mpv && m_mpv->isRecording()) return;
    QString dir = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    if (!QDir(dir).exists()) {
        dir = QDir::homePath();
    }
    int idx = m_formatCombo ? m_formatCombo->currentIndex() : 0;
    QString ext = (idx == 0 ? "mp4" : (idx == 1 ? "mkv" : (idx == 2 ? "gif" : "webp")));
    if (m_pathEdit) {
        m_pathEdit->setText(QString("%1/PetPlayer_Record_%2.%3")
                                .arg(dir)
                                .arg(QDateTime::currentSecsSinceEpoch())
                                .arg(ext));
    }
}

void VideoRecordDialog::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Escape ||
        (event->key() == Qt::Key_G && (event->modifiers() & Qt::ControlModifier))) {
        hide();
        event->accept();
        return;
    }
    QDialog::keyPressEvent(event);
}

void VideoRecordDialog::updateUiState() {
    if (!m_mpv) return;
    bool rec = m_mpv->isRecording();
    if (rec) {
        m_recordBtn->setText("Stop Recording");
        m_recordBtn->setStyleSheet("background-color: #e81123; color: white;");
        m_pathEdit->setEnabled(false);
        m_formatCombo->setEnabled(false);
    } else {
        m_recordBtn->setText("Start Recording");
        m_recordBtn->setStyleSheet("");
        m_pathEdit->setEnabled(true);
        m_formatCombo->setEnabled(true);
    }
}

void VideoRecordDialog::onToggleRecord() {
    if (!m_mpv) return;
    if (!m_mpv->isRecording()) {
        QString targetPath = m_pathEdit->text().trimmed();
        int fmtIdx = m_formatCombo->currentIndex();
        QString fmt = (fmtIdx == 0 ? "mp4" : (fmtIdx == 1 ? "mkv" : (fmtIdx == 2 ? "gif" : "webp")));
        m_mpv->startRecording(targetPath, fmt);
    } else {
        m_mpv->stopRecording();
    }
    updateUiState();
}

// 9. Thumbnail Sheet Dialog
ThumbnailSheetDialog::ThumbnailSheetDialog(MpvController *mpv, QWidget *parent)
    : QDialog(parent), m_mpv(mpv)
{
    setWindowTitle("Thumbnail Sheet / Storyboard Creator");
    resize(460, 220);
    setStyleSheet(PetPlayerTheme::STYLESHEET);

    auto *layout = new QVBoxLayout(this);
    auto *form = new QGridLayout();

    form->addWidget(new QLabel("Grid Layout:", this), 0, 0);
    m_gridCombo = new QComboBox(this);
    m_gridCombo->addItems({"3 x 3 (9 Thumbnails)", "4 x 4 (16 Thumbnails)", "5 x 5 (25 Thumbnails)"});
    form->addWidget(m_gridCombo, 0, 1);

    form->addWidget(new QLabel("Save Directory:", this), 1, 0);
    m_outDirEdit = new QLineEdit(this);
    m_outDirEdit->setText(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
    form->addWidget(m_outDirEdit, 1, 1);
    layout->addLayout(form);

    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 100);
    m_progress->setValue(0);
    layout->addWidget(m_progress);

    auto *btnLayout = new QHBoxLayout();
    m_genBtn = new QPushButton("Generate Sheet", this);
    m_cancelBtn = new QPushButton("Cancel", this);
    m_cancelBtn->setEnabled(false);
    auto *btnClose = new QPushButton("Close", this);
    btnLayout->addWidget(m_genBtn);
    btnLayout->addWidget(m_cancelBtn);
    btnLayout->addStretch();
    btnLayout->addWidget(btnClose);
    layout->addLayout(btnLayout);

    connect(m_genBtn, &QPushButton::clicked, this, &ThumbnailSheetDialog::onGenerate);
    connect(m_cancelBtn, &QPushButton::clicked, this, [this]() {
        m_cancelled = true;
        if (m_activeProc) {
            m_activeProc->kill();
        }
        m_genBtn->setEnabled(true);
        m_cancelBtn->setEnabled(false);
        m_progress->setValue(0);
    });
    connect(btnClose, &QPushButton::clicked, this, &QDialog::accept);
}

ThumbnailSheetDialog::~ThumbnailSheetDialog() {
    m_cancelled = true;
    if (m_activeProc) {
        m_activeProc->kill();
        m_activeProc->waitForFinished(500);
    }
}

void ThumbnailSheetDialog::onGenerate() {
    if (!m_mpv) return;
    QString curFile = m_mpv->getCurrentFile();
    double duration = m_mpv->getDuration();
    if (curFile.isEmpty() || duration <= 0) {
        QMessageBox::warning(this, "No Video", "Please play a valid video file before generating storyboard.");
        return;
    }

    int rows = 3, cols = 3;
    if (m_gridCombo->currentIndex() == 1) { rows = 4; cols = 4; }
    else if (m_gridCombo->currentIndex() == 2) { rows = 5; cols = 5; }
    int total = rows * cols;

    m_cancelled = false;
    m_genBtn->setEnabled(false);
    m_cancelBtn->setEnabled(true);
    m_progress->setValue(5);

    QString outDir = m_outDirEdit->text().trimmed();
    QDir().mkpath(outDir);
    QString ffmpegBin = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpegBin.isEmpty()) {
        QMessageBox::warning(this, "FFmpeg Not Found", "Install ffmpeg to generate thumbnail storyboards.");
        m_genBtn->setEnabled(true);
        m_cancelBtn->setEnabled(false);
        return;
    }

    auto tempDir = std::make_shared<QTemporaryDir>();
    if (!tempDir->isValid()) {
        QMessageBox::critical(this, "Error", "Failed to create temporary directory for storyboard frames.");
        m_genBtn->setEnabled(true);
        m_cancelBtn->setEnabled(false);
        return;
    }

    QList<double> timestamps;
    for (int i = 0; i < total; ++i) {
        timestamps.append((duration * (i + 1)) / (total + 1.0));
    }

    struct ExtractionState {
        int index = 0;
        int total = 0;
        int rows = 0;
        int cols = 0;
        double duration = 0.0;
        QString curFile;
        QString outDir;
        QString ffmpegBin;
        QList<double> timestamps;
    };

    auto state = std::make_shared<ExtractionState>();
    state->index = 0;
    state->total = total;
    state->rows = rows;
    state->cols = cols;
    state->duration = duration;
    state->curFile = curFile;
    state->outDir = outDir;
    state->ffmpegBin = ffmpegBin;
    state->timestamps = timestamps;

    auto stepExtract = std::make_shared<std::function<void()>>();
    *stepExtract = [this, tempDir, state, stepExtract]() {
        if (m_cancelled) {
            m_activeProc = nullptr;
            m_genBtn->setEnabled(true);
            m_cancelBtn->setEnabled(false);
            return;
        }
        if (state->index >= state->total) {
            m_activeProc = nullptr;
            m_cancelBtn->setEnabled(false);
            // Composite all frames into final storyboard image
            int cellW = 320, cellH = 180;
            int headerH = 60;
            int sheetW = state->cols * cellW;
            int sheetH = headerH + state->rows * cellH;

            QImage sheet(sheetW, sheetH, QImage::Format_RGB32);
            sheet.fill(QColor("#181818"));

            QPainter painter(&sheet);
            painter.setRenderHint(QPainter::Antialiasing, true);

            // Header
            painter.setPen(QColor("#ffffff"));
            painter.setFont(QFont("Sans Serif", 11, QFont::Bold));
            QFileInfo fi(state->curFile);
            painter.drawText(16, 26, QString("Pet Player Storyboard: %1").arg(fi.fileName()));
            painter.setFont(QFont("Sans Serif", 9));
            painter.setPen(QColor("#aaaaaa"));
            painter.drawText(16, 46, QString("File Size: %1 MB | Duration: %2 | Grid: %3x%4")
                .arg(fi.size() / (1024.0 * 1024.0), 0, 'f', 2)
                .arg(PetPlayerTheme::formatTime(state->duration))
                .arg(state->cols).arg(state->rows));

            // Cells
            for (int i = 0; i < state->total; ++i) {
                int r = i / state->cols;
                int c = i % state->cols;
                int x = c * cellW;
                int y = headerH + r * cellH;

                QString framePath = QString("%1/frame_%2.jpg").arg(tempDir->path()).arg(i);
                QImage frame(framePath);
                if (!frame.isNull()) {
                    painter.drawImage(x, y, frame);
                } else {
                    painter.fillRect(x, y, cellW, cellH, QColor("#222222"));
                }

                // Timestamp badge
                QString tText = PetPlayerTheme::formatTime(state->timestamps[i]);
                painter.fillRect(x + cellW - 65, y + cellH - 22, 60, 18, QColor(0, 0, 0, 180));
                painter.setPen(QColor("#ffffff"));
                painter.setFont(QFont("Sans Serif", 8, QFont::Bold));
                painter.drawText(x + cellW - 60, y + cellH - 8, tText);
            }
            painter.end();

            QString outFinal = QString("%1/%2_storyboard.jpg").arg(state->outDir).arg(fi.completeBaseName());
            sheet.save(outFinal, "JPEG", 90);

            m_progress->setValue(100);
            m_genBtn->setEnabled(true);
            if (m_mpv) {
                m_mpv->showOsdMessage(QString("Storyboard Generated: %1").arg(QFileInfo(outFinal).fileName()));
            }
            QMessageBox::information(this, "Storyboard Created", QString("Thumbnail sheet saved to:\n%1").arg(outFinal));
            return;
        }

        int i = state->index;
        QString framePath = QString("%1/frame_%2.jpg").arg(tempDir->path()).arg(i);
        auto *proc = new QProcess(this);
        m_activeProc = proc;
        QStringList args = {"-ss", QString::number(state->timestamps[i], 'f', 2), "-i", state->curFile, "-vframes", "1", "-s", "320x180", "-q:v", "3", "-y", framePath};

        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), [this, proc, tempDir, state, stepExtract](int, QProcess::ExitStatus) {
            proc->deleteLater();
            if (m_activeProc == proc) {
                m_activeProc = nullptr;
            }
            if (m_cancelled) {
                m_genBtn->setEnabled(true);
                m_cancelBtn->setEnabled(false);
                return;
            }
            state->index++;
            m_progress->setValue(5 + static_cast<int>(state->index * 90.0 / state->total));
            (*stepExtract)();
        });

        proc->start(state->ffmpegBin, args);
    };

    (*stepExtract)();
}

// 10. Sleep Timer Dialog
SleepTimerDialog::SleepTimerDialog(bool isTimerActive, int remainingMinutes, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Sleep Timer & Auto-Shutdown");
    resize(380, 200);
    setStyleSheet(PetPlayerTheme::STYLESHEET);

    auto *layout = new QVBoxLayout(this);

    if (isTimerActive) {
        m_statusLabel = new QLabel(QString("Active Timer: ~%1 minutes remaining").arg(remainingMinutes), this);
        m_statusLabel->setStyleSheet("color: #ffaa00; font-weight: bold; font-size: 13px;");
        layout->addWidget(m_statusLabel);
    }

    auto *form = new QGridLayout();
    form->addWidget(new QLabel("Action:", this), 0, 0);
    m_actionCombo = new QComboBox(this);
    m_actionCombo->addItems({"Exit Pet Player", "Suspend / Sleep PC", "Shutdown PC"});
    form->addWidget(m_actionCombo, 0, 1);

    form->addWidget(new QLabel("Delay:", this), 1, 0);
    m_minutesSpin = new QSpinBox(this);
    m_minutesSpin->setRange(1, 480);
    m_minutesSpin->setValue(60);
    m_minutesSpin->setSuffix(" minutes");
    form->addWidget(m_minutesSpin, 1, 1);
    layout->addLayout(form);

    auto *btnLayout = new QHBoxLayout();
    auto *btnStart = new QPushButton("Start Timer", this);
    btnLayout->addWidget(btnStart);

    if (isTimerActive) {
        m_btnCancelTimer = new QPushButton("Cancel Active Timer", this);
        m_btnCancelTimer->setStyleSheet("background-color: #c42b1c; color: white;");
        connect(m_btnCancelTimer, &QPushButton::clicked, this, &SleepTimerDialog::onCancelTimer);
        btnLayout->addWidget(m_btnCancelTimer);
    }

    auto *btnClose = new QPushButton("Close", this);
    btnLayout->addWidget(btnClose);
    layout->addLayout(btnLayout);

    connect(btnStart, &QPushButton::clicked, this, &SleepTimerDialog::onStart);
    connect(btnClose, &QPushButton::clicked, this, &QDialog::reject);
}

void SleepTimerDialog::onStart() {
    emit sleepActionTriggered(m_actionCombo->currentIndex(), m_minutesSpin->value());
    accept();
}

void SleepTimerDialog::onCancelTimer() {
    emit cancelTimerRequested();
    accept();
}

// 10b. Shutdown Countdown Dialog
ShutdownCountdownDialog::ShutdownCountdownDialog(int actionType, int timeoutSeconds, QWidget *parent)
    : QDialog(parent, Qt::Dialog | Qt::WindowStaysOnTopHint | Qt::FramelessWindowHint),
      m_remainingSeconds(timeoutSeconds),
      m_actionType(actionType)
{
    setModal(true);
    resize(420, 220);
    setStyleSheet(
        "QDialog { background-color: #1e1e1e; border: 2px solid #e81123; border-radius: 8px; }"
        "QLabel { color: #ffffff; }"
        "QPushButton { background-color: #e81123; color: white; font-weight: bold; font-size: 14px; padding: 10px 18px; border-radius: 4px; }"
        "QPushButton:hover { background-color: #f12b3c; }"
        "QProgressBar { border: 1px solid #444; border-radius: 4px; text-align: center; background: #111; height: 16px; }"
        "QProgressBar::chunk { background-color: #e81123; border-radius: 3px; }"
    );

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 20, 20, 20);
    layout->setSpacing(10);

    QString actionStr = (actionType == 1 ? "Suspend / Sleep" : (actionType == 2 ? "System Shutdown" : "Exit Pet Player"));
    auto *titleLbl = new QLabel(QString("⚠ AUTO-%1 WARNING").arg(actionStr.toUpper()), this);
    titleLbl->setStyleSheet("color: #ff4444; font-size: 15px; font-weight: bold;");
    titleLbl->setAlignment(Qt::AlignCenter);
    layout->addWidget(titleLbl);

    m_msgLabel = new QLabel(QString("The computer will %1 automatically.").arg(actionType == 1 ? "suspend" : (actionType == 2 ? "shut down" : "exit")), this);
    m_msgLabel->setStyleSheet("color: #dddddd; font-size: 12px;");
    m_msgLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_msgLabel);

    m_timerLabel = new QLabel(QString("%1s").arg(m_remainingSeconds), this);
    m_timerLabel->setStyleSheet("color: #ff5555; font-size: 32px; font-weight: bold;");
    m_timerLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_timerLabel);

    m_progress = new QProgressBar(this);
    m_progress->setRange(0, timeoutSeconds);
    m_progress->setValue(timeoutSeconds);
    m_progress->setTextVisible(false);
    layout->addWidget(m_progress);

    auto *btnCancel = new QPushButton("CANCEL AUTO-SHUTDOWN (Esc)", this);
    connect(btnCancel, &QPushButton::clicked, this, [this]() {
        if (m_timer) m_timer->stop();
        emit countdownAborted();
        reject();
    });
    layout->addWidget(btnCancel);

    m_timer = new QTimer(this);
    m_timer->setInterval(1000);
    connect(m_timer, &QTimer::timeout, this, &ShutdownCountdownDialog::onTick);
    m_timer->start();
}

void ShutdownCountdownDialog::onTick() {
    m_remainingSeconds--;
    if (m_timerLabel) m_timerLabel->setText(QString("%1s").arg(m_remainingSeconds));
    if (m_progress) m_progress->setValue(m_remainingSeconds);
    if (m_remainingSeconds <= 0) {
        if (m_timer) m_timer->stop();
        emit countdownExpired();
        accept();
    }
}

void ShutdownCountdownDialog::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Escape || event->key() == Qt::Key_Space) {
        if (m_timer) m_timer->stop();
        emit countdownAborted();
        reject();
        return;
    }
    QDialog::keyPressEvent(event);
}

// 11. Capture Device Dialog
CaptureDeviceDialog::CaptureDeviceDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("Open Capture Device");
    resize(420, 150);
    setStyleSheet(PetPlayerTheme::STYLESHEET);

    auto *layout = new QVBoxLayout(this);
    auto *form = new QGridLayout();

    form->addWidget(new QLabel("Capture Source:", this), 0, 0);
    m_sourceCombo = new QComboBox(this);
    m_sourceCombo->addItems({"Webcam / V4L2 Device", "Screen Capture (X11 Grab)"});
    form->addWidget(m_sourceCombo, 0, 1);

    form->addWidget(new QLabel("Device Path / Spec:", this), 1, 0);
    m_deviceEdit = new QLineEdit("/dev/video0", this);
    form->addWidget(m_deviceEdit, 1, 1);
    layout->addLayout(form);

    connect(m_sourceCombo, &QComboBox::currentIndexChanged, [this](int idx) {
        m_deviceEdit->setText(idx == 0 ? "/dev/video0" : ":0.0");
    });

    auto *btnLayout = new QHBoxLayout();
    auto *btnOpen = new QPushButton("Open Device", this);
    auto *btnCancel = new QPushButton("Cancel", this);
    btnLayout->addWidget(btnOpen);
    btnLayout->addWidget(btnCancel);
    layout->addLayout(btnLayout);

    connect(btnOpen, &QPushButton::clicked, this, &CaptureDeviceDialog::onOpen);
    connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
}

void CaptureDeviceDialog::onOpen() {
    QString dev = m_deviceEdit->text().trimmed();
    QString src;
    if (m_sourceCombo->currentIndex() == 0) {
        if (!dev.isEmpty() && !QFile::exists(dev)) {
            QMessageBox::warning(this, "Capture Device", QString("Device node does not exist: %1\nPlease check that your webcam or capture device is connected.").arg(dev));
            return;
        }
        src = "av://v4l2:" + dev;
    } else {
        src = "av://lavfi:x11grab?video_size=1920x1080&i=" + dev;
    }
    emit deviceSelected(src);
    accept();
}
