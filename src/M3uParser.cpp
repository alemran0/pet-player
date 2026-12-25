#include "M3uParser.h"
#include <QRegularExpression>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QUrl>

bool M3uParser::isHlsVideoStream(const QString &content) {
    if (content.contains("#EXT-X-TARGETDURATION") || content.contains("#EXT-X-MEDIA-SEQUENCE")) {
        return true;
    }
    if (content.contains("#EXT-X-STREAM-INF")) {
        // If it's a master playlist with bitrate variants, but doesn't have channel group-title or multiple EXTINFs
        if (!content.contains("group-title=", Qt::CaseInsensitive) && !content.contains("#EXTINF:", Qt::CaseInsensitive)) {
            return true;
        }
    }
    return false;
}

bool M3uParser::isM3uPlaylist(const QString &content) {
    if (isHlsVideoStream(content)) {
        return false;
    }

    if (content.contains("#EXTINF:", Qt::CaseInsensitive) ||
        content.trimmed().startsWith("#EXTM3U", Qt::CaseInsensitive) ||
        content.contains("[playlist]", Qt::CaseInsensitive)) { // PLS format
        return true;
    }

    // Check if plain text has multiple URL lines
    QStringList lines = content.split('\n', Qt::SkipEmptyParts);
    int urlCount = 0;
    for (const QString &rawLine : lines) {
        QString l = rawLine.trimmed();
        if (l.startsWith("http://", Qt::CaseInsensitive) || l.startsWith("https://", Qt::CaseInsensitive)) {
            urlCount++;
            if (urlCount >= 2) return true;
        }
    }

    return false;
}

QList<PlaylistItem> M3uParser::parse(const QString &rawContent, const QString &baseUrlOrPath) {
    QList<PlaylistItem> items;
    QString content = rawContent;
    if (content.startsWith(QChar(0xFEFF))) {
        content.remove(0, 1);
    }

    // Check for PLS format
    if (content.contains("[playlist]", Qt::CaseInsensitive)) {
        QStringList lines = content.split('\n', Qt::SkipEmptyParts);
        QMap<int, QString> files;
        QMap<int, QString> titles;
        QRegularExpression reFile("^File(\\d+)=(.*)$", QRegularExpression::CaseInsensitiveOption);
        QRegularExpression reTitle("^Title(\\d+)=(.*)$", QRegularExpression::CaseInsensitiveOption);

        for (const QString &rawLine : lines) {
            QString line = rawLine.trimmed();
            auto mF = reFile.match(line);
            if (mF.hasMatch()) {
                files[mF.captured(1).toInt()] = mF.captured(2).trimmed();
                continue;
            }
            auto mT = reTitle.match(line);
            if (mT.hasMatch()) {
                titles[mT.captured(1).toInt()] = mT.captured(2).trimmed();
            }
        }

        for (auto it = files.constBegin(); it != files.constEnd(); ++it) {
            int idx = it.key();
            PlaylistItem pi;
            pi.url = it.value();
            pi.title = titles.value(idx, QFileInfo(pi.url).fileName());
            pi.group = "PLS Playlist";
            items.append(pi);
        }
        return items;
    }

    // Standard / Extended M3U parser
    QStringList lines = content.split('\n');
    PlaylistItem current;

    static const QRegularExpression reGroup(QStringLiteral("group-title=\"([^\"]*)\"|group-title=([^ ,]+)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reName(QStringLiteral("tvg-name=\"([^\"]*)\"|tvg-name=([^ ,]+)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reLogo(QStringLiteral("tvg-logo=\"([^\"]*)\"|tvg-logo=([^ ,]+)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reId(QStringLiteral("tvg-id=\"([^\"]*)\"|tvg-id=([^ ,]+)"), QRegularExpression::CaseInsensitiveOption);

    for (const QString &rawLine : lines) {
        QString line = rawLine.trimmed();
        if (line.isEmpty()) continue;

        if (line.startsWith("#EXTINF:", Qt::CaseInsensitive)) {
            current = PlaylistItem();

            // Extract attributes
            auto mGroup = reGroup.match(line);
            if (mGroup.hasMatch()) {
                current.group = !mGroup.captured(1).isEmpty() ? mGroup.captured(1).trimmed() : mGroup.captured(2).trimmed();
            }

            auto mName = reName.match(line);
            if (mName.hasMatch()) {
                current.tvgName = !mName.captured(1).isEmpty() ? mName.captured(1).trimmed() : mName.captured(2).trimmed();
            }

            auto mLogo = reLogo.match(line);
            if (mLogo.hasMatch()) {
                current.logo = !mLogo.captured(1).isEmpty() ? mLogo.captured(1).trimmed() : mLogo.captured(2).trimmed();
            }

            auto mId = reId.match(line);
            if (mId.hasMatch()) {
                current.tvgId = !mId.captured(1).isEmpty() ? mId.captured(1).trimmed() : mId.captured(2).trimmed();
            }

            // Extract title after the comma
            int commaIdx = line.lastIndexOf(',');
            if (commaIdx != -1 && commaIdx + 1 < line.length()) {
                current.title = line.mid(commaIdx + 1).trimmed();
            } else if (!current.tvgName.isEmpty()) {
                current.title = current.tvgName;
            }

            // Extract duration if present
            int colonIdx = line.indexOf(':');
            if (colonIdx != -1 && commaIdx > colonIdx) {
                QString durStr = line.mid(colonIdx + 1, commaIdx - colonIdx - 1).trimmed().split(' ').first();
                bool ok = false;
                double d = durStr.toDouble(&ok);
                if (ok) current.duration = d;
            }
        } else if (line.startsWith("#EXTGRP:", Qt::CaseInsensitive)) {
            current.group = line.mid(8).trimmed();
        } else if (line.startsWith("#")) {
            // Other # comments or tags (skip)
            continue;
        } else {
            // URL or file path line
            QString streamUrl = line;

            // Resolve relative path / URL if base is given
            if (!baseUrlOrPath.isEmpty() &&
                !streamUrl.startsWith("http://", Qt::CaseInsensitive) &&
                !streamUrl.startsWith("https://", Qt::CaseInsensitive) &&
                !streamUrl.startsWith("rtmp://", Qt::CaseInsensitive) &&
                !streamUrl.startsWith("rtsp://", Qt::CaseInsensitive) &&
                !streamUrl.startsWith("/")) {
                if (baseUrlOrPath.startsWith("http://", Qt::CaseInsensitive) || baseUrlOrPath.startsWith("https://", Qt::CaseInsensitive)) {
                    streamUrl = QUrl(baseUrlOrPath).resolved(QUrl(streamUrl)).toString();
                } else if (QFile::exists(baseUrlOrPath)) {
                    streamUrl = QFileInfo(baseUrlOrPath).dir().absoluteFilePath(streamUrl);
                }
            }

            current.url = streamUrl;

            if (current.title.isEmpty()) {
                if (!current.tvgName.isEmpty()) {
                    current.title = current.tvgName;
                } else {
                    QUrl u(streamUrl);
                    QString fileName = u.fileName();
                    if (fileName.isEmpty()) fileName = u.path().section('/', -1);
                    current.title = fileName.isEmpty() ? streamUrl : fileName;
                }
            }

            if (current.group.isEmpty()) {
                current.group = "General";
            }

            items.append(current);
            current = PlaylistItem();
        }
    }

    return items;
}

QList<PlaylistItem> M3uParser::parseFile(const QString &filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QString content = QString::fromUtf8(file.readAll());
    file.close();
    return parse(content, filePath);
}
