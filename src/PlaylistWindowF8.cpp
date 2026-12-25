#include "PlaylistWindowF8.h"
#include "Theme.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMenu>
#include <QFileDialog>
#include <QDirIterator>
#include <QRandomGenerator>
#include <QClipboard>
#include <QApplication>
#include <QDesktopServices>
#include <QUrl>
#include <QInputDialog>
#include <QKeyEvent>
#include <QTabBar>
#include <QSettings>
#include <QSet>
#include <QMap>
#include <QNetworkRequest>
#include <QFileInfo>
#include <random>
#include <algorithm>

PlaylistWindowF8::PlaylistWindowF8(QWidget *parent)
    : QWidget(parent, Qt::Tool)
{
    setWindowTitle("Playlist - Pet Player (F8)");
    resize(380, 560);
    setObjectName("PlaylistWindowF8");
    setStyleSheet(PetPlayerTheme::STYLESHEET);

    m_watcher = new QFileSystemWatcher(this);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, &PlaylistWindowF8::onWatchedFolderChanged);

    m_healthNam = new QNetworkAccessManager(this);
    m_healthNam->setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);

    setupUi();
}

PlaylistWindowF8::~PlaylistWindowF8() {
    stopHealthChecks();
}

void PlaylistWindowF8::setupListWidget(QListWidget *w) {
    w->setDragDropMode(QAbstractItemView::InternalMove);
    w->setContextMenuPolicy(Qt::CustomContextMenu);
    w->setSelectionMode(QAbstractItemView::ExtendedSelection);
    connect(w, &QListWidget::itemDoubleClicked, this, &PlaylistWindowF8::onItemDoubleClicked);
    connect(w, &QListWidget::itemActivated, this, &PlaylistWindowF8::onItemDoubleClicked);
    connect(w, &QListWidget::customContextMenuRequested, this, &PlaylistWindowF8::onContextMenu);
    connect(w->model(), &QAbstractItemModel::rowsMoved, this, [this, w]() {
        syncItemsFromWidget(w);
    });
}

void PlaylistWindowF8::setupUi() {
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(6, 6, 6, 6);
    mainLayout->setSpacing(4);

    m_tabs = new QTabWidget(this);
    mainLayout->addWidget(m_tabs);

    // Tab 1: Default Queue
    auto *tabDefault = new QWidget(this);
    auto *t1Layout = new QVBoxLayout(tabDefault);
    t1Layout->setContentsMargins(2, 2, 2, 2);

    auto *defList = new QListWidget(this);
    setupListWidget(defList);
    t1Layout->addWidget(defList);

    m_tabs->addTab(tabDefault, "Default");
    m_albums.append(Album{"Default", defList, {}, -1});

    // Add "+" tab for new album
    m_tabs->addTab(new QWidget(this), "+ Album");
    connect(m_tabs, &QTabWidget::tabBarClicked, [this](int idx) {
        if (idx == m_tabs->count() - 1) {
            onNewAlbum();
        }
    });

    connect(m_tabs, &QTabWidget::currentChanged, [this](int idx) {
        m_shuffleFiles.clear();
        if (idx >= 0 && idx < m_albums.size()) {
            m_previousAlbumIdx = idx;
            updateCategoryList();
            applyFilter();
            emit playlistChanged(getFiles());
        }
    });

    // Context menu on tab bar for rename / delete
    if (m_tabs->tabBar()) {
        m_tabs->tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(m_tabs->tabBar(), &QWidget::customContextMenuRequested, [this](const QPoint &pos) {
            int tabIdx = m_tabs->tabBar()->tabAt(pos);
            if (tabIdx < 0 || tabIdx >= m_albums.size()) return;
            QMenu menu(this);
            menu.addAction("Rename Album...", [this, tabIdx]() {
                bool ok;
                QString newName = QInputDialog::getText(this, "Rename Album", "New Name:", QLineEdit::Normal, m_albums[tabIdx].name, &ok);
                if (ok && !newName.trimmed().isEmpty()) {
                    m_albums[tabIdx].name = newName.trimmed();
                    m_tabs->setTabText(tabIdx, newName.trimmed());
                    savePlaylist();
                }
            });
            if (tabIdx > 0) { // Don't delete Default album
                menu.addAction("Delete Album", [this, tabIdx]() {
                    m_tabs->removeTab(tabIdx);
                    m_albums.removeAt(tabIdx);
                    m_tabs->setCurrentIndex(std::max(0, tabIdx - 1));
                    savePlaylist();
                });
            }
            menu.exec(m_tabs->tabBar()->mapToGlobal(pos));
        });
    }

    // Category / Group filter dropdown
    m_comboCategory = new QComboBox(this);
    m_comboCategory->addItem("All Categories (0)", QString());
    m_comboCategory->setStyleSheet(
        "QComboBox { background: #232323; color: #eee; border: 1px solid #383838; padding: 4px; border-radius: 3px; font-size: 11px; }"
        "QComboBox::drop-down { subcontrol-origin: padding; subcontrol-position: top right; width: 18px; border-left: 1px solid #383838; }"
        "QComboBox QAbstractItemView { background: #1a1a1a; color: #eee; selection-background-color: #0078d7; }"
    );
    connect(m_comboCategory, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        applyFilter();
    });
    mainLayout->addWidget(m_comboCategory);

    // Search box
    m_searchBox = new QLineEdit(this);
    m_searchBox->setPlaceholderText("Filter channels / files (space acts as AND)...");
    connect(m_searchBox, &QLineEdit::textChanged, this, &PlaylistWindowF8::onSearchTextChanged);
    mainLayout->addWidget(m_searchBox);

    // Channel count status
    m_lblChannelCount = new QLabel("0 channels", this);
    m_lblChannelCount->setStyleSheet("color: #888; font-size: 11px; padding: 1px 4px;");
    mainLayout->addWidget(m_lblChannelCount);

    // Buttons
    auto *btnLayout = new QHBoxLayout();
    btnLayout->setSpacing(4);

    m_btnAdd = new QPushButton("+ Add", this);
    connect(m_btnAdd, &QPushButton::clicked, this, &PlaylistWindowF8::onAddButtonClicked);
    btnLayout->addWidget(m_btnAdd);

    m_btnDel = new QPushButton("- Del", this);
    connect(m_btnDel, &QPushButton::clicked, this, &PlaylistWindowF8::onDelButtonClicked);
    btnLayout->addWidget(m_btnDel);

    m_btnSort = new QPushButton("Sort ▾", this);
    connect(m_btnSort, &QPushButton::clicked, this, &PlaylistWindowF8::onSortClicked);
    btnLayout->addWidget(m_btnSort);

    m_btnCheckStatus = new QPushButton("Check Health", this);
    m_btnCheckStatus->setToolTip("Check reachability of all channels and mark offline ones red");
    connect(m_btnCheckStatus, &QPushButton::clicked, this, &PlaylistWindowF8::checkChannelsHealth);
    btnLayout->addWidget(m_btnCheckStatus);

    m_btnRepeat = new QPushButton("Repeat: Off", this);
    connect(m_btnRepeat, &QPushButton::clicked, this, &PlaylistWindowF8::onCycleRepeat);
    btnLayout->addWidget(m_btnRepeat);

    m_btnShuffle = new QPushButton("Shuffle", this);
    m_btnShuffle->setCheckable(true);
    connect(m_btnShuffle, &QPushButton::clicked, this, &PlaylistWindowF8::onToggleShuffle);
    btnLayout->addWidget(m_btnShuffle);

    mainLayout->addLayout(btnLayout);

    loadPlaylist();
}

int PlaylistWindowF8::currentAlbumIndex() const {
    int idx = m_tabs->currentIndex();
    if (idx < 0 || idx >= m_albums.size()) return 0;
    return idx;
}

QListWidget* PlaylistWindowF8::currentListWidget() const {
    int idx = currentAlbumIndex();
    if (idx >= 0 && idx < m_albums.size()) {
        return m_albums[idx].listWidget;
    }
    return nullptr;
}

PlaylistWindowF8::Album* PlaylistWindowF8::currentAlbum() {
    int idx = currentAlbumIndex();
    if (idx >= 0 && idx < m_albums.size()) {
        return &m_albums[idx];
    }
    return nullptr;
}

QStringList PlaylistWindowF8::getFiles() const {
    int idx = currentAlbumIndex();
    if (idx >= 0 && idx < m_albums.size()) {
        QStringList list;
        for (const auto &item : m_albums[idx].items) {
            list.append(item.url);
        }
        return list;
    }
    return QStringList();
}

int PlaylistWindowF8::getCurrentIndex() const {
    int idx = currentAlbumIndex();
    if (idx >= 0 && idx < m_albums.size()) {
        return m_albums[idx].currentIndex;
    }
    return -1;
}

int PlaylistWindowF8::getTotalCount() const {
    int idx = currentAlbumIndex();
    if (idx >= 0 && idx < m_albums.size()) {
        return m_albums[idx].items.size();
    }
    return 0;
}

PlaylistItem PlaylistWindowF8::getCurrentPlaylistItem() const {
    int idx = currentAlbumIndex();
    if (idx >= 0 && idx < m_albums.size()) {
        const auto &alb = m_albums[idx];
        if (alb.currentIndex >= 0 && alb.currentIndex < alb.items.size()) {
            return alb.items[alb.currentIndex];
        }
    }
    return PlaylistItem();
}

void PlaylistWindowF8::syncItemsFromWidget(QListWidget *w) {
    for (auto &album : m_albums) {
        if (album.listWidget == w) {
            QList<PlaylistItem> updated;
            for (int i = 0; i < w->count(); ++i) {
                auto *it = w->item(i);
                PlaylistItem pi;
                pi.url = it->data(Qt::UserRole).toString();
                pi.title = it->data(Qt::UserRole + 1).toString();
                pi.group = it->data(Qt::UserRole + 2).toString();
                pi.logo = it->data(Qt::UserRole + 3).toString();
                updated.append(pi);
            }
            album.items = updated;
            emit playlistChanged(getFiles());
            break;
        }
    }
    updateCategoryList();
    applyFilter();
    savePlaylist();
}

void PlaylistWindowF8::onNewAlbum() {
    bool ok;
    QString name = QInputDialog::getText(this, "New Playlist Album", "Album Name:", QLineEdit::Normal, "Favorites", &ok);
    if (ok && !name.trimmed().isEmpty()) {
        auto *tabNew = new QWidget(this);
        auto *lay = new QVBoxLayout(tabNew);
        lay->setContentsMargins(2, 2, 2, 2);

        auto *newList = new QListWidget(this);
        setupListWidget(newList);
        lay->addWidget(newList);

        int newIdx = m_tabs->count() - 1;
        m_tabs->insertTab(newIdx, tabNew, name.trimmed());
        m_albums.append(Album{name.trimmed(), newList, {}, -1});
        m_tabs->setCurrentIndex(newIdx);
    } else {
        m_tabs->setCurrentIndex(m_previousAlbumIdx);
    }
}

void PlaylistWindowF8::addPlaylistItems(const QList<PlaylistItem> &items, const QString &albumName) {
    if (items.isEmpty()) return;

    Album *alb = nullptr;
    if (!albumName.isEmpty()) {
        for (int i = 0; i < m_albums.size(); ++i) {
            if (m_albums[i].name.compare(albumName, Qt::CaseInsensitive) == 0) {
                alb = &m_albums[i];
                m_tabs->setCurrentIndex(i);
                break;
            }
        }
    }
    if (!alb) alb = currentAlbum();
    if (!alb || !alb->listWidget) return;

    m_shuffleFiles.clear();
    alb->listWidget->setUpdatesEnabled(false);

    for (const auto &item : items) {
        if (item.url.isEmpty()) continue;

        // Prevent exact duplicates
        bool exists = false;
        for (const auto &existing : alb->items) {
            if (existing.url == item.url) {
                exists = true;
                break;
            }
        }
        if (exists) continue;

        alb->items.append(item);

        QString disp = item.group.isEmpty() ? item.title : QString("[%1] %2").arg(item.group, item.title);
        auto *wItem = new QListWidgetItem(disp, alb->listWidget);
        wItem->setData(Qt::UserRole, item.url);
        wItem->setData(Qt::UserRole + 1, item.title);
        wItem->setData(Qt::UserRole + 2, item.group);
        wItem->setData(Qt::UserRole + 3, item.logo);

        QString tip = QString("<b>%1</b>").arg(item.title);
        if (!item.group.isEmpty()) tip += QString("<br>Category: %1").arg(item.group);
        tip += QString("<br>URL: %1").arg(item.url);
        wItem->setToolTip(tip);
    }

    alb->listWidget->setUpdatesEnabled(true);
    updateCategoryList();
    applyFilter();
    emit playlistChanged(getFiles());
    savePlaylist();
    checkChannelsHealth();
}

void PlaylistWindowF8::loadM3uPlaylist(const QList<PlaylistItem> &items, const QString &albumName) {
    if (items.isEmpty()) return;
    m_shuffleFiles.clear();

    QString tabName = albumName.trimmed().isEmpty() ? "IPTV" : albumName.trimmed();

    int targetIdx = -1;
    for (int i = 0; i < m_albums.size(); ++i) {
        if (m_albums[i].name.compare(tabName, Qt::CaseInsensitive) == 0) {
            targetIdx = i;
            break;
        }
    }

    if (targetIdx == -1) {
        auto *tabWidget = new QWidget(this);
        auto *lay = new QVBoxLayout(tabWidget);
        lay->setContentsMargins(2, 2, 2, 2);

        auto *lw = new QListWidget(this);
        setupListWidget(lw);
        lay->addWidget(lw);

        targetIdx = m_tabs->count() - 1;
        m_tabs->insertTab(targetIdx, tabWidget, tabName);
        m_albums.append(Album{tabName, lw, {}, -1});
    }

    m_tabs->setCurrentIndex(targetIdx);
    auto *alb = &m_albums[targetIdx];
    alb->items = items;
    alb->currentIndex = 0;

    alb->listWidget->setUpdatesEnabled(false);
    alb->listWidget->clear();

    for (const auto &item : items) {
        QString disp = item.group.isEmpty() ? item.title : QString("[%1] %2").arg(item.group, item.title);
        auto *wItem = new QListWidgetItem(disp, alb->listWidget);
        wItem->setData(Qt::UserRole, item.url);
        wItem->setData(Qt::UserRole + 1, item.title);
        wItem->setData(Qt::UserRole + 2, item.group);
        wItem->setData(Qt::UserRole + 3, item.logo);

        QString tip = QString("<b>%1</b>").arg(item.title);
        if (!item.group.isEmpty()) tip += QString("<br>Category: %1").arg(item.group);
        tip += QString("<br>URL: %1").arg(item.url);
        wItem->setToolTip(tip);
    }

    if (alb->listWidget->count() > 0) {
        alb->listWidget->setCurrentRow(0);
    }
    alb->listWidget->setUpdatesEnabled(true);

    updateCategoryList();
    applyFilter();
    emit playlistChanged(getFiles());
    savePlaylist();
    checkChannelsHealth();
}

void PlaylistWindowF8::addFiles(const QStringList &paths) {
    QList<PlaylistItem> itemsToAdd;
    for (const QString &path : paths) {
        if (path.isEmpty()) continue;
        QFileInfo fi(path);
        QString ext = fi.suffix().toLower();
        if (ext == "m3u" || ext == "m3u8" || ext == "pls") {
            auto m3uItems = M3uParser::parseFile(path);
            if (!m3uItems.isEmpty()) {
                addPlaylistItems(m3uItems, fi.completeBaseName());
                continue;
            }
        }
        PlaylistItem pi;
        pi.url = path;
        pi.title = fi.fileName();
        pi.group = QString();
        itemsToAdd.append(pi);
    }
    if (!itemsToAdd.isEmpty()) {
        addPlaylistItems(itemsToAdd);
    }
}

void PlaylistWindowF8::addFolder(const QString &folderPath) {
    QStringList exts = {
        "*.mp4", "*.mkv", "*.avi", "*.mov", "*.webm", "*.flv", "*.mp3",
        "*.flac", "*.wav", "*.m4v", "*.ts", "*.wmv", "*.ogg", "*.m4a",
        "*.aac", "*.opus", "*.3gp", "*.mpg", "*.mpeg", "*.m3u", "*.m3u8"
    };
    QDirIterator it(folderPath, exts, QDir::Files, QDirIterator::Subdirectories);
    QStringList found;
    QSet<QString> dirsToWatch;
    dirsToWatch.insert(folderPath);
    QDirIterator dirIt(folderPath, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (dirIt.hasNext()) {
        dirsToWatch.insert(dirIt.next());
    }
    while (it.hasNext()) {
        QString f = it.next();
        found.append(f);
        dirsToWatch.insert(QFileInfo(f).path());
    }
    found.sort();
    addFiles(found);

    for (const auto &d : dirsToWatch) {
        if (!m_watcher->directories().contains(d)) {
            m_watcher->addPath(d);
        }
    }
    savePlaylist();
}

void PlaylistWindowF8::onWatchedFolderChanged(const QString &path) {
    addFolder(path);
}

void PlaylistWindowF8::setCurrentFile(const QString &path) {
    auto *alb = currentAlbum();
    if (!alb || !alb->listWidget) return;

    for (int i = 0; i < alb->items.size(); ++i) {
        if (alb->items[i].url == path) {
            alb->currentIndex = i;
            break;
        }
    }

    for (int i = 0; i < alb->listWidget->count(); ++i) {
        auto *item = alb->listWidget->item(i);
        if (item->data(Qt::UserRole).toString() == path) {
            alb->listWidget->setCurrentItem(item);
            break;
        }
    }
    savePlaylist();
}

void PlaylistWindowF8::refillShuffleDeck() {
    auto *alb = currentAlbum();
    if (!alb) return;
    m_shuffleFiles.clear();
    QString curUrl = (alb->currentIndex >= 0 && alb->currentIndex < alb->items.size()) ? alb->items[alb->currentIndex].url : QString();
    for (const auto &item : alb->items) {
        if (item.url != curUrl) {
            m_shuffleFiles.append(item.url);
        }
    }
    std::random_device rd;
    std::mt19937 g(rd());
    std::shuffle(m_shuffleFiles.begin(), m_shuffleFiles.end(), g);
}

PlaylistItem PlaylistWindowF8::getNextPlaylistItem() {
    auto *alb = currentAlbum();
    if (!alb || alb->items.isEmpty()) return PlaylistItem();

    auto isVisible = [alb](int idx) {
        if (!alb->listWidget || idx < 0 || idx >= alb->listWidget->count()) return true;
        return !alb->listWidget->item(idx)->isHidden();
    };

    if (m_repeatMode == "One" && alb->currentIndex >= 0 && alb->currentIndex < alb->items.size()) {
        return alb->items[alb->currentIndex];
    }

    if (m_isShuffle) {
        while (!m_shuffleFiles.isEmpty()) {
            QString nextUrl = m_shuffleFiles.takeFirst();
            for (int i = 0; i < alb->items.size(); ++i) {
                if (alb->items[i].url == nextUrl && isVisible(i)) {
                    alb->currentIndex = i;
                    setCurrentFile(nextUrl);
                    return alb->items[i];
                }
            }
        }
        if (m_repeatMode == "All") {
            refillShuffleDeck();
            while (!m_shuffleFiles.isEmpty()) {
                QString nextUrl = m_shuffleFiles.takeFirst();
                for (int i = 0; i < alb->items.size(); ++i) {
                    if (alb->items[i].url == nextUrl && isVisible(i)) {
                        alb->currentIndex = i;
                        setCurrentFile(nextUrl);
                        return alb->items[i];
                    }
                }
            }
        }
        return PlaylistItem();
    }

    int nextIdx = alb->currentIndex + 1;
    while (nextIdx < alb->items.size() && !isVisible(nextIdx)) {
        nextIdx++;
    }
    if (nextIdx >= alb->items.size()) {
        if (m_repeatMode == "All") {
            nextIdx = 0;
            while (nextIdx < alb->items.size() && !isVisible(nextIdx)) {
                nextIdx++;
            }
            if (nextIdx >= alb->items.size()) return PlaylistItem();
        } else {
            return PlaylistItem();
        }
    }

    alb->currentIndex = nextIdx;
    setCurrentFile(alb->items[nextIdx].url);
    return alb->items[nextIdx];
}

PlaylistItem PlaylistWindowF8::getPrevPlaylistItem() {
    auto *alb = currentAlbum();
    if (!alb || alb->items.isEmpty()) return PlaylistItem();

    auto isVisible = [alb](int idx) {
        if (!alb->listWidget || idx < 0 || idx >= alb->listWidget->count()) return true;
        return !alb->listWidget->item(idx)->isHidden();
    };

    if (m_repeatMode == "One" && alb->currentIndex >= 0 && alb->currentIndex < alb->items.size()) {
        return alb->items[alb->currentIndex];
    }

    int prevIdx = alb->currentIndex - 1;
    while (prevIdx >= 0 && !isVisible(prevIdx)) {
        prevIdx--;
    }
    if (prevIdx < 0) {
        if (m_repeatMode == "All") {
            prevIdx = alb->items.size() - 1;
            while (prevIdx >= 0 && !isVisible(prevIdx)) {
                prevIdx--;
            }
            if (prevIdx < 0) return PlaylistItem();
        } else {
            return PlaylistItem();
        }
    }

    alb->currentIndex = prevIdx;
    setCurrentFile(alb->items[prevIdx].url);
    return alb->items[prevIdx];
}

QString PlaylistWindowF8::getNextFile() {
    return getNextPlaylistItem().url;
}

QString PlaylistWindowF8::getPrevFile() {
    return getPrevPlaylistItem().url;
}

void PlaylistWindowF8::onItemDoubleClicked(QListWidgetItem *item) {
    if (!item) return;
    QString path = item->data(Qt::UserRole).toString();
    QString title = item->data(Qt::UserRole + 1).toString();

    auto *alb = currentAlbum();
    if (alb) {
        for (int i = 0; i < alb->items.size(); ++i) {
            if (alb->items[i].url == path) {
                alb->currentIndex = i;
                break;
            }
        }
    }
    emit itemSelected(path, title);
}

void PlaylistWindowF8::updateCategoryList() {
    auto *alb = currentAlbum();
    if (!m_comboCategory) return;
    m_comboCategory->blockSignals(true);
    QString currentSelection = m_comboCategory->currentData().toString();
    m_comboCategory->clear();

    if (!alb || alb->items.isEmpty()) {
        m_comboCategory->addItem("All Categories (0)", QString());
        m_comboCategory->blockSignals(false);
        return;
    }

    QMap<QString, int> groupCounts;
    for (const auto &item : alb->items) {
        QString grp = item.group.trimmed();
        if (grp.isEmpty()) grp = "General";
        groupCounts[grp]++;
    }

    m_comboCategory->addItem(QString("All Categories (%1)").arg(alb->items.size()), QString());
    int selectIdx = 0;
    int idx = 1;
    for (auto it = groupCounts.constBegin(); it != groupCounts.constEnd(); ++it, ++idx) {
        m_comboCategory->addItem(QString("%1 (%2)").arg(it.key()).arg(it.value()), it.key());
        if (it.key() == currentSelection) selectIdx = idx;
    }
    m_comboCategory->setCurrentIndex(selectIdx);
    m_comboCategory->blockSignals(false);
}

void PlaylistWindowF8::applyFilter() {
    auto *alb = currentAlbum();
    if (!alb || !alb->listWidget) {
        if (m_lblChannelCount) m_lblChannelCount->setText("0 channels");
        return;
    }

    QString selectedCategory = m_comboCategory ? m_comboCategory->currentData().toString() : QString();
    QString query = m_searchBox ? m_searchBox->text().trimmed().toLower() : QString();
    QStringList tokens = query.split(' ', Qt::SkipEmptyParts);

    int visibleCount = 0;
    alb->listWidget->setUpdatesEnabled(false);
    for (int i = 0; i < alb->listWidget->count(); ++i) {
        auto *it = alb->listWidget->item(i);
        QString itemGroup = it->data(Qt::UserRole + 2).toString();
        if (itemGroup.isEmpty()) itemGroup = "General";
        QString itemTitle = it->data(Qt::UserRole + 1).toString().toLower();
        QString itemUrl = it->data(Qt::UserRole).toString().toLower();

        bool catMatch = selectedCategory.isEmpty() || (itemGroup == selectedCategory);
        bool textMatch = true;
        for (const auto &token : tokens) {
            if (!itemTitle.contains(token) && !itemGroup.toLower().contains(token) && !itemUrl.contains(token)) {
                textMatch = false;
                break;
            }
        }
        bool visible = catMatch && textMatch;
        bool offline = it->data(Qt::UserRole + 4).isValid() && !it->data(Qt::UserRole + 4).toBool();
        if (m_hideOffline && offline) visible = false;
        it->setHidden(!visible);
        if (visible) visibleCount++;
    }
    alb->listWidget->setUpdatesEnabled(true);

    int offlineCount = 0;
    for (int i = 0; i < alb->listWidget->count(); ++i) {
        auto *it = alb->listWidget->item(i);
        if (it->data(Qt::UserRole + 4).isValid() && !it->data(Qt::UserRole + 4).toBool()) {
            offlineCount++;
        }
    }

    if (m_lblChannelCount) {
        QString text;
        if (visibleCount == alb->items.size()) {
            text = QString("%1 channels").arg(alb->items.size());
        } else {
            text = QString("Showing %1 / %2 channels").arg(visibleCount).arg(alb->items.size());
        }
        if (offlineCount > 0) {
            text += QString(" (<font color='#FF5252'>%1 offline</font>)").arg(offlineCount);
        }
        m_lblChannelCount->setText(text);
    }
}

void PlaylistWindowF8::onSearchTextChanged(const QString &query) {
    Q_UNUSED(query);
    applyFilter();
}

void PlaylistWindowF8::onAddButtonClicked() {
    QMenu menu(this);
    menu.addAction("Add File(s)...", [this]() {
        QStringList files = QFileDialog::getOpenFileNames(this, "Add Files to Playlist", "",
            "Media & Playlists (*.mp4 *.mkv *.avi *.mov *.mp3 *.flac *.wav *.webm *.wmv *.m3u *.m3u8 *.pls);;All Files (*.*)");
        if (!files.isEmpty()) addFiles(files);
    });
    menu.addAction("Add Folder...", [this]() {
        QString dir = QFileDialog::getExistingDirectory(this, "Add Folder to Playlist");
        if (!dir.isEmpty()) addFolder(dir);
    });
    menu.addAction("Add URL / Network Stream...", [this]() {
        bool ok = false;
        QString url = QInputDialog::getText(this, "Add URL or M3U Playlist", "Stream / Playlist URL:", QLineEdit::Normal, "", &ok);
        if (ok && !url.trimmed().isEmpty()) {
            emit itemSelected(url.trimmed());
        }
    });
    menu.addAction("Open M3U Playlist File...", [this]() {
        QString file = QFileDialog::getOpenFileName(this, "Open M3U Playlist", "", "Playlists (*.m3u *.m3u8 *.pls);;All Files (*.*)");
        if (!file.isEmpty()) {
            auto items = M3uParser::parseFile(file);
            if (!items.isEmpty()) {
                loadM3uPlaylist(items, QFileInfo(file).completeBaseName());
            } else {
                addFiles({file});
            }
        }
    });
    menu.addSeparator();
    menu.addAction("Clear Entire Playlist", [this]() {
        auto *alb = currentAlbum();
        if (!alb || !alb->listWidget) return;
        m_shuffleFiles.clear();
        alb->items.clear();
        alb->listWidget->clear();
        alb->currentIndex = -1;
        updateCategoryList();
        applyFilter();
        emit playlistChanged({});
        savePlaylist();
    });
    menu.exec(m_btnAdd->mapToGlobal(QPoint(0, m_btnAdd->height())));
}

void PlaylistWindowF8::onDelButtonClicked() {
    auto *alb = currentAlbum();
    if (!alb || !alb->listWidget) return;
    m_shuffleFiles.clear();
    auto selectedItems = alb->listWidget->selectedItems();
    for (auto *it : selectedItems) {
        QString path = it->data(Qt::UserRole).toString();
        for (int i = 0; i < alb->items.size(); ++i) {
            if (alb->items[i].url == path) {
                alb->items.removeAt(i);
                break;
            }
        }
        delete alb->listWidget->takeItem(alb->listWidget->row(it));
    }
    if (alb->currentIndex >= alb->items.size()) {
        alb->currentIndex = alb->items.isEmpty() ? -1 : (alb->items.size() - 1);
    }
    updateCategoryList();
    applyFilter();
    emit playlistChanged(getFiles());
    savePlaylist();
}

void PlaylistWindowF8::onSortClicked() {
    auto *alb = currentAlbum();
    if (!alb) return;
    int idx = currentAlbumIndex();

    QMenu menu(this);
    menu.addAction("Sort by Channel / Title (A-Z)", [this, alb, idx]() {
        m_shuffleFiles.clear();
        std::sort(alb->items.begin(), alb->items.end(), [](const PlaylistItem &a, const PlaylistItem &b) {
            return a.title.toLower() < b.title.toLower();
        });
        refreshList(idx);
    });
    menu.addAction("Sort by Category", [this, alb, idx]() {
        m_shuffleFiles.clear();
        std::sort(alb->items.begin(), alb->items.end(), [](const PlaylistItem &a, const PlaylistItem &b) {
            if (a.group.toLower() == b.group.toLower()) return a.title.toLower() < b.title.toLower();
            return a.group.toLower() < b.group.toLower();
        });
        refreshList(idx);
    });
    menu.addAction("Reverse Playlist", [this, alb, idx]() {
        m_shuffleFiles.clear();
        std::reverse(alb->items.begin(), alb->items.end());
        refreshList(idx);
    });
    menu.exec(m_btnSort->mapToGlobal(QPoint(0, m_btnSort->height())));
}

void PlaylistWindowF8::refreshList(int albumIdx) {
    if (albumIdx < 0 || albumIdx >= m_albums.size()) return;
    auto &alb = m_albums[albumIdx];
    if (!alb.listWidget) return;

    QString curUrl;
    if (alb.currentIndex >= 0 && alb.currentIndex < alb.items.size()) {
        curUrl = alb.items[alb.currentIndex].url;
    }

    alb.listWidget->setUpdatesEnabled(false);
    alb.listWidget->clear();
    for (const auto &item : alb.items) {
        QString disp = item.group.isEmpty() ? item.title : QString("[%1] %2").arg(item.group, item.title);
        auto *wItem = new QListWidgetItem(disp, alb.listWidget);
        wItem->setData(Qt::UserRole, item.url);
        wItem->setData(Qt::UserRole + 1, item.title);
        wItem->setData(Qt::UserRole + 2, item.group);
        wItem->setData(Qt::UserRole + 3, item.logo);

        QString tip = QString("<b>%1</b>").arg(item.title);
        if (!item.group.isEmpty()) tip += QString("<br>Category: %1").arg(item.group);
        tip += QString("<br>URL: %1").arg(item.url);
        wItem->setToolTip(tip);

        if (!curUrl.isEmpty() && item.url == curUrl) {
            alb.listWidget->setCurrentItem(wItem);
        }
    }
    alb.listWidget->setUpdatesEnabled(true);

    if (!curUrl.isEmpty()) {
        for (int i = 0; i < alb.items.size(); ++i) {
            if (alb.items[i].url == curUrl) {
                alb.currentIndex = i;
                break;
            }
        }
    }
    if (m_isShuffle) refillShuffleDeck();
    updateCategoryList();
    applyFilter();
    emit playlistChanged(getFiles());
    savePlaylist();
}

void PlaylistWindowF8::onCycleRepeat() {
    if (m_repeatMode == "Off") {
        m_repeatMode = "All";
        m_btnRepeat->setText("Repeat: All");
    } else if (m_repeatMode == "All") {
        m_repeatMode = "One";
        m_btnRepeat->setText("Repeat: One");
    } else {
        m_repeatMode = "Off";
        m_btnRepeat->setText("Repeat: Off");
    }
    savePlaylist();
}

void PlaylistWindowF8::onToggleShuffle() {
    m_isShuffle = m_btnShuffle->isChecked();
    m_shuffleFiles.clear();
    if (m_isShuffle) refillShuffleDeck();
    savePlaylist();
}

void PlaylistWindowF8::onContextMenu(const QPoint &pos) {
    auto *lw = currentListWidget();
    if (!lw) return;
    auto *item = lw->itemAt(pos);
    QMenu menu(this);

    if (item) {
        QString url = item->data(Qt::UserRole).toString();
        QString title = item->data(Qt::UserRole + 1).toString();
        QString group = item->data(Qt::UserRole + 2).toString();

        menu.addAction("Play Channel / Item", [this, item]() { onItemDoubleClicked(item); });
        menu.addAction("Copy URL / Path", [url]() {
            QApplication::clipboard()->setText(url);
        });

        if (!group.isEmpty() && m_comboCategory) {
            menu.addAction(QString("Filter by Category: %1").arg(group), [this, group]() {
                int idx = m_comboCategory->findData(group);
                if (idx != -1) m_comboCategory->setCurrentIndex(idx);
            });
        }

        menu.addSeparator();
        menu.addAction("Remove from Playlist", [this, item, lw, url]() {
            auto *alb = currentAlbum();
            m_shuffleFiles.clear();
            if (alb) {
                for (int i = 0; i < alb->items.size(); ++i) {
                    if (alb->items[i].url == url) {
                        alb->items.removeAt(i);
                        break;
                    }
                }
            }
            delete lw->takeItem(lw->row(item));
            updateCategoryList();
            applyFilter();
            if (alb) emit playlistChanged(getFiles());
            savePlaylist();
        });

        if (QFile::exists(url)) {
            menu.addAction("Open Containing Folder", [url]() {
                QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(url).path()));
            });
        }

        if (m_albums.size() > 1) {
            QMenu *moveMenu = menu.addMenu("Move to Album");
            int curIdx = currentAlbumIndex();
            for (int a = 0; a < m_albums.size(); ++a) {
                if (a == curIdx) continue;
                QString targetAlbum = m_albums[a].name;
                moveMenu->addAction(targetAlbum, [this, a, url]() {
                    auto *cur = currentAlbum();
                    if (!cur) return;
                    PlaylistItem itemToMove;
                    for (int i = 0; i < cur->items.size(); ++i) {
                        if (cur->items[i].url == url) {
                            itemToMove = cur->items.takeAt(i);
                            break;
                        }
                    }
                    if (!itemToMove.url.isEmpty()) {
                        m_albums[a].items.append(itemToMove);
                        refreshList(a);
                        refreshList(currentAlbumIndex());
                        savePlaylist();
                    }
                });
            }
        }
        menu.addSeparator();
    }

    menu.addAction("Check Channels Reachability (Health Check)", this, &PlaylistWindowF8::checkChannelsHealth);
    menu.addAction(m_hideOffline ? "Show All Channels (Including Offline)" : "Hide Offline Channels", this, &PlaylistWindowF8::toggleHideOfflineChannels);
    menu.addAction("Remove Offline Channels", this, &PlaylistWindowF8::removeOfflineChannels);
    menu.addAction("Remove Duplicate Entries", this, &PlaylistWindowF8::removeDuplicates);
    menu.addSeparator();

    menu.addAction("Remove Missing Files", [this]() {
        auto *alb = currentAlbum();
        if (!alb) return;
        m_shuffleFiles.clear();
        QList<PlaylistItem> remaining;
        for (const auto &p : alb->items) {
            if (p.url.startsWith("http") || QFile::exists(p.url)) {
                remaining.append(p);
            }
        }
        alb->items = remaining;
        refreshList(currentAlbumIndex());
    });

    menu.addAction("Clear Entire Playlist", [this]() {
        auto *alb = currentAlbum();
        if (!alb || !alb->listWidget) return;
        m_shuffleFiles.clear();
        alb->items.clear();
        alb->listWidget->clear();
        alb->currentIndex = -1;
        updateCategoryList();
        applyFilter();
        emit playlistChanged(getFiles());
        savePlaylist();
    });

    menu.exec(lw->mapToGlobal(pos));
}

void PlaylistWindowF8::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Escape) {
        hide();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Delete) {
        onDelButtonClicked();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        auto *lw = currentListWidget();
        if (lw && lw->currentItem()) {
            onItemDoubleClicked(lw->currentItem());
            event->accept();
            return;
        }
    }
    QWidget::keyPressEvent(event);
}

void PlaylistWindowF8::savePlaylist() {
    QSettings s("PetPlayerLinux", "PetPlayer");
    s.setValue("playlist/albumCount", m_albums.size());
    for (int i = 0; i < m_albums.size(); ++i) {
        s.setValue(QString("playlist/album_%1_name").arg(i), m_albums[i].name);
        QStringList urls;
        QStringList titles;
        QStringList groups;
        for (const auto &item : m_albums[i].items) {
            urls.append(item.url);
            titles.append(item.title);
            groups.append(item.group);
        }
        s.setValue(QString("playlist/album_%1_items").arg(i), urls);
        s.setValue(QString("playlist/album_%1_titles").arg(i), titles);
        s.setValue(QString("playlist/album_%1_groups").arg(i), groups);
        s.setValue(QString("playlist/album_%1_current").arg(i), m_albums[i].currentIndex);
    }
    s.setValue("playlist/repeatMode", m_repeatMode);
    s.setValue("playlist/isShuffle", m_isShuffle);
    s.setValue("playlist/currentTab", currentAlbumIndex());
}

void PlaylistWindowF8::loadPlaylist() {
    QSettings s("PetPlayerLinux", "PetPlayer");
    if (!s.contains("playlist/albumCount")) return;
    int count = s.value("playlist/albumCount", 0).toInt();
    if (count <= 0) return;

    while (m_tabs->count() > 1) {
        m_tabs->removeTab(0);
    }
    m_albums.clear();

    for (int i = 0; i < count; ++i) {
        QString name = s.value(QString("playlist/album_%1_name").arg(i), i == 0 ? "Default" : QString("Album %1").arg(i)).toString();
        QStringList urls = s.value(QString("playlist/album_%1_items").arg(i)).toStringList();
        QStringList titles = s.value(QString("playlist/album_%1_titles").arg(i)).toStringList();
        QStringList groups = s.value(QString("playlist/album_%1_groups").arg(i)).toStringList();
        int curIdx = s.value(QString("playlist/album_%1_current").arg(i), -1).toInt();

        auto *tabWidget = new QWidget(this);
        auto *lay = new QVBoxLayout(tabWidget);
        lay->setContentsMargins(2, 2, 2, 2);

        auto *lw = new QListWidget(this);
        setupListWidget(lw);
        lay->addWidget(lw);

        int insertPos = m_tabs->count() - 1;
        m_tabs->insertTab(insertPos, tabWidget, name);

        QList<PlaylistItem> pItems;
        lw->setUpdatesEnabled(false);
        for (int j = 0; j < urls.size(); ++j) {
            PlaylistItem pi;
            pi.url = urls[j];
            pi.title = (j < titles.size() && !titles[j].isEmpty()) ? titles[j] : QFileInfo(pi.url).fileName();
            pi.group = (j < groups.size()) ? groups[j] : QString();

            pItems.append(pi);

            QString disp = pi.group.isEmpty() ? pi.title : QString("[%1] %2").arg(pi.group, pi.title);
            auto *it = new QListWidgetItem(disp, lw);
            it->setData(Qt::UserRole, pi.url);
            it->setData(Qt::UserRole + 1, pi.title);
            it->setData(Qt::UserRole + 2, pi.group);

            QString tip = QString("<b>%1</b>").arg(pi.title);
            if (!pi.group.isEmpty()) tip += QString("<br>Category: %1").arg(pi.group);
            tip += QString("<br>URL: %1").arg(pi.url);
            it->setToolTip(tip);
        }
        lw->setUpdatesEnabled(true);

        m_albums.append(Album{name, lw, pItems, curIdx});

        if (curIdx >= 0 && curIdx < lw->count()) {
            lw->setCurrentRow(curIdx);
        }
    }

    m_repeatMode = s.value("playlist/repeatMode", "Off").toString();
    m_btnRepeat->setText(QString("Repeat: %1").arg(m_repeatMode));

    m_isShuffle = s.value("playlist/isShuffle", false).toBool();
    m_btnShuffle->setChecked(m_isShuffle);

    int targetTab = s.value("playlist/currentTab", 0).toInt();
    if (targetTab >= 0 && targetTab < m_albums.size()) {
        m_tabs->setCurrentIndex(targetTab);
    }
    updateCategoryList();
    applyFilter();
}

void PlaylistWindowF8::markChannelFailed(const QString &url, const QString &reason) {
    for (auto &alb : m_albums) {
        if (!alb.listWidget) continue;
        for (int i = 0; i < alb.listWidget->count(); ++i) {
            auto *it = alb.listWidget->item(i);
            if (it->data(Qt::UserRole).toString() == url) {
                it->setForeground(QBrush(QColor("#FF5252")));
                it->setData(Qt::UserRole + 4, false); // online = false
                QString tip = it->toolTip();
                if (!tip.contains("[Offline]")) {
                    QString r = reason.isEmpty() ? "Unreachable" : reason;
                    it->setToolTip(tip + QString("<br><font color='#FF5252'><b>[Offline: %1]</b></font>").arg(r));
                }
            }
        }
    }
    applyFilter();
}

void PlaylistWindowF8::markChannelOk(const QString &url, const QString &detail) {
    Q_UNUSED(detail);
    for (auto &alb : m_albums) {
        if (!alb.listWidget) continue;
        for (int i = 0; i < alb.listWidget->count(); ++i) {
            auto *it = alb.listWidget->item(i);
            if (it->data(Qt::UserRole).toString() == url) {
                it->setForeground(QBrush(QColor("#EEEEEE")));
                it->setData(Qt::UserRole + 4, true); // online = true
            }
        }
    }
    applyFilter();
}

void PlaylistWindowF8::stopHealthChecks() {
    ++m_healthRunId;
    m_healthQueue.clear();
    m_healthInFlight = 0;
    const auto replies = m_healthReplies;
    m_healthReplies.clear();
    for (const auto &r : replies) {
        if (r) {
            r->disconnect(this);
            r->abort();
            r->deleteLater();
        }
    }
}

void PlaylistWindowF8::pumpHealthChecks(uint64_t runId) {
    if (runId != m_healthRunId || !m_healthNam) return;
    constexpr int kMaxConcurrent = 16;
    static const char *kAgent = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 PetPlayer";

    while (m_healthInFlight < kMaxConcurrent && !m_healthQueue.isEmpty()) {
        const QString url = m_healthQueue.takeFirst().trimmed();
        if (url.isEmpty()) continue;

        if (!url.startsWith("http://", Qt::CaseInsensitive) && !url.startsWith("https://", Qt::CaseInsensitive)) {
            if (QFileInfo::exists(url)) markChannelOk(url, "File exists");
            else markChannelFailed(url, "File not found");
            continue;
        }

        QNetworkRequest req{QUrl(url)};
        req.setRawHeader("User-Agent", kAgent);
        req.setRawHeader("Range", "bytes=0-1024");
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setTransferTimeout(3000);

        ++m_healthInFlight;
        QNetworkReply *reply = m_healthNam->get(req);
        m_healthReplies.append(reply);
        connect(reply, &QObject::destroyed, this, [this, reply]() {
            m_healthReplies.removeAll(reply);
        });
        connect(reply, &QNetworkReply::finished, this, [this, reply, runId, url]() {
            reply->deleteLater();
            if (runId != m_healthRunId) return;
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

            // Some servers reject Range requests (405/416); retry once with HEAD
            if ((status == 405 || status == 416) && m_healthNam) {
                QNetworkRequest headReq{QUrl(url)};
                headReq.setRawHeader("User-Agent", kAgent);
                headReq.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
                headReq.setTransferTimeout(3000);
                QNetworkReply *headReply = m_healthNam->head(headReq);
                m_healthReplies.append(headReply);
                connect(headReply, &QObject::destroyed, this, [this, headReply]() {
                    m_healthReplies.removeAll(headReply);
                });
                connect(headReply, &QNetworkReply::finished, this, [this, headReply, runId, url]() {
                    headReply->deleteLater();
                    if (runId != m_healthRunId) return;
                    const int hs = headReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                    if (hs == 200 || hs == 206 || hs == 301 || hs == 302 || hs == 307 || hs == 308) {
                        markChannelOk(url, QString("HTTP %1").arg(hs));
                    } else {
                        markChannelFailed(url, hs > 0 ? QString("HTTP %1").arg(hs) : headReply->errorString());
                    }
                    --m_healthInFlight;
                    pumpHealthChecks(runId);
                });
                return;
            }

            if (status == 200 || status == 206 || status == 301 || status == 302 || status == 307 || status == 308) {
                markChannelOk(url, QString("HTTP %1").arg(status));
            } else if (reply->error() == QNetworkReply::OperationCanceledError) {
                markChannelFailed(url, "Timeout");
            } else if (reply->error() == QNetworkReply::ConnectionRefusedError) {
                markChannelFailed(url, "Refused");
            } else {
                markChannelFailed(url, status > 0 ? QString("HTTP %1").arg(status) : reply->errorString());
            }
            --m_healthInFlight;
            pumpHealthChecks(runId);
        });
    }

    if (m_healthInFlight == 0 && m_healthQueue.isEmpty()) {
        if (m_btnCheckStatus) {
            m_btnCheckStatus->setText("Check Health");
            m_btnCheckStatus->setEnabled(true);
        }
        applyFilter();
    }
}

void PlaylistWindowF8::checkChannelsHealth() {
    auto *alb = currentAlbum();
    if (!alb || alb->items.isEmpty()) return;

    stopHealthChecks();
    const uint64_t runId = m_healthRunId;

    if (m_btnCheckStatus) {
        m_btnCheckStatus->setText("Checking...");
        m_btnCheckStatus->setEnabled(false);
    }

    for (const auto &it : alb->items) {
        m_healthQueue.append(it.url);
    }
    pumpHealthChecks(runId);
}

void PlaylistWindowF8::toggleHideOfflineChannels() {
    m_hideOffline = !m_hideOffline;
    applyFilter();
}

void PlaylistWindowF8::removeOfflineChannels() {
    auto *alb = currentAlbum();
    if (!alb) return;
    m_shuffleFiles.clear();
    QList<PlaylistItem> remaining;
    for (const auto &p : alb->items) {
        bool offline = false;
        if (alb->listWidget) {
            for (int i = 0; i < alb->listWidget->count(); ++i) {
                auto *it = alb->listWidget->item(i);
                if (it->data(Qt::UserRole).toString() == p.url) {
                    if (it->data(Qt::UserRole + 4).isValid() && !it->data(Qt::UserRole + 4).toBool()) {
                        offline = true;
                    }
                    break;
                }
            }
        }
        if (!offline) {
            remaining.append(p);
        }
    }
    alb->items = remaining;
    refreshList(currentAlbumIndex());
    savePlaylist();
}

void PlaylistWindowF8::removeDuplicates() {
    auto *alb = currentAlbum();
    if (!alb) return;
    m_shuffleFiles.clear();
    QSet<QString> seen;
    QList<PlaylistItem> unique;
    for (const auto &p : alb->items) {
        if (!seen.contains(p.url)) {
            seen.insert(p.url);
            unique.append(p);
        }
    }
    alb->items = unique;
    refreshList(currentAlbumIndex());
    savePlaylist();
}
