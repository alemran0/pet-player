#pragma once

#include <QWidget>
#include <QTabWidget>
#include <QListWidget>
#include <QLineEdit>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QFileSystemWatcher>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QStringList>
#include <QList>
#include <cstdint>
#include "M3uParser.h"

class PlaylistWindowF8 : public QWidget {
    Q_OBJECT
public:
    explicit PlaylistWindowF8(QWidget *parent = nullptr);
    ~PlaylistWindowF8() override;

    void addFiles(const QStringList &paths);
    void addFolder(const QString &folderPath);
    void addPlaylistItems(const QList<PlaylistItem> &items, const QString &albumName = QString());
    void loadM3uPlaylist(const QList<PlaylistItem> &items, const QString &albumName);
    void setCurrentFile(const QString &path);

    QString getNextFile();
    QString getPrevFile();
    PlaylistItem getNextPlaylistItem();
    PlaylistItem getPrevPlaylistItem();
    PlaylistItem getCurrentPlaylistItem() const;
    int getCurrentIndex() const;
    int getTotalCount() const;
    QStringList getFiles() const;
    void removeSelected() { onDelButtonClicked(); }

    void checkChannelsHealth();
    void markChannelFailed(const QString &url, const QString &reason = QString());
    void markChannelOk(const QString &url, const QString &detail = QString());
    void removeOfflineChannels();
    void toggleHideOfflineChannels();
    void removeDuplicates();

signals:
    void itemSelected(const QString &path, const QString &title = QString());
    void playlistChanged(const QStringList &items);

private slots:
    void onItemDoubleClicked(QListWidgetItem *item);
    void onSearchTextChanged(const QString &query);
    void onAddButtonClicked();
    void onDelButtonClicked();
    void onSortClicked();
    void onCycleRepeat();
    void onToggleShuffle();
    void onNewAlbum();
    void onContextMenu(const QPoint &pos);
    void onWatchedFolderChanged(const QString &path);

protected:
    void keyPressEvent(QKeyEvent *event) override;

private:
    struct Album {
        QString name;
        QListWidget *listWidget = nullptr;
        QList<PlaylistItem> items;
        int currentIndex = -1;
    };

    void setupUi();
    void refreshList(int albumIdx);
    int currentAlbumIndex() const;
    QListWidget* currentListWidget() const;
    Album* currentAlbum();
    void syncItemsFromWidget(QListWidget *w);
    void setupListWidget(QListWidget *w);
    void refillShuffleDeck();
    void savePlaylist();
    void loadPlaylist();
    void applyFilter();
    void updateCategoryList();

    QTabWidget *m_tabs = nullptr;
    QComboBox *m_comboCategory = nullptr;
    QLineEdit *m_searchBox = nullptr;
    QLabel *m_lblChannelCount = nullptr;
    QPushButton *m_btnAdd = nullptr;
    QPushButton *m_btnDel = nullptr;
    QPushButton *m_btnSort = nullptr;
    QPushButton *m_btnCheckStatus = nullptr;
    QPushButton *m_btnRepeat = nullptr;
    QPushButton *m_btnShuffle = nullptr;

    QList<Album> m_albums;
    QString m_repeatMode = "Off"; // "Off", "All", "One"
    bool m_isShuffle = false;
    QStringList m_shuffleFiles;

    QFileSystemWatcher *m_watcher = nullptr;
    QNetworkAccessManager *m_healthNam = nullptr;
    QList<QPointer<QNetworkReply>> m_healthReplies;
    QStringList m_healthQueue;
    int m_healthInFlight = 0;
    uint64_t m_healthRunId = 0;
    void pumpHealthChecks(uint64_t runId);
    void stopHealthChecks();
    bool m_hideOffline = false;
    int m_previousAlbumIdx = 0;
};
