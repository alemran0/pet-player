#pragma once

#include <QString>
#include <QStringList>
#include <QList>

struct PlaylistItem {
    QString url;         // Media stream URL or absolute file path
    QString title;       // Display title (e.g. "A2 CNN Albania")
    QString group;       // Category/Group title (e.g. "Albania", "News")
    QString logo;        // Optional tvg-logo URL
    QString tvgId;       // Optional tvg-id
    QString tvgName;     // Optional tvg-name
    double duration = -1.0;
};

class M3uParser {
public:
    // Determine if content represents an M3U multi-channel/track playlist
    static bool isM3uPlaylist(const QString &content);

    // Determine if content is a single HLS video stream (segment chunks or bitrate master playlist)
    static bool isHlsVideoStream(const QString &content);

    // Parse M3U content string into PlaylistItems
    static QList<PlaylistItem> parse(const QString &content, const QString &baseUrlOrPath = QString());

    // Parse a local M3U / M3U8 / PLS file
    static QList<PlaylistItem> parseFile(const QString &filePath);
};
