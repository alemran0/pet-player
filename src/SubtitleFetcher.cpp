#include "SubtitleFetcher.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>
#include <cstring>
#include <zlib.h>

namespace {

constexpr qint64 kMaxDownloadBytes = 10 * 1024 * 1024; // 10 MiB safety cap
constexpr qint64 kMaxHtmlBytes = 2 * 1024 * 1024;
const char *kUserAgent = "Mozilla/5.0 (X11; Linux x86_64; rv:128.0) Gecko/20100101 Firefox/128.0";

uint16_t readLe16(const uchar *p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

uint32_t readLe32(const uchar *p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

bool inflateRaw(const uchar *inData, size_t inSize, qint64 expectedMax, QByteArray &out) {
    z_stream zs{};
    zs.next_in = const_cast<Bytef*>(reinterpret_cast<const Bytef*>(inData));
    zs.avail_in = static_cast<uInt>(inSize);
    if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) {
        return false;
    }

    out.clear();
    uchar buf[32768];
    int ret = Z_OK;
    while (ret == Z_OK) {
        zs.next_out = buf;
        zs.avail_out = sizeof(buf);
        ret = inflate(&zs, 0);
        if (ret != Z_OK && ret != Z_STREAM_END) {
            inflateEnd(&zs);
            return false;
        }
        size_t produced = sizeof(buf) - zs.avail_out;
        if (static_cast<qint64>(out.size()) + static_cast<qint64>(produced) > expectedMax) {
            inflateEnd(&zs);
            return false;
        }
        out.append(reinterpret_cast<const char*>(buf), static_cast<qsizetype>(produced));
    }
    inflateEnd(&zs);
    return ret == Z_STREAM_END;
}

QByteArray readReplyBounded(QNetworkReply *reply, qint64 maxBytes, bool *overflowed = nullptr) {
    if (overflowed) *overflowed = false;
    if (!reply) return {};
    QByteArray data;
    while (!reply->atEnd()) {
        QByteArray chunk = reply->read(65536);
        if (chunk.isEmpty()) break;
        if (static_cast<qint64>(data.size()) + chunk.size() > maxBytes) {
            if (overflowed) *overflowed = true;
            return {};
        }
        data.append(chunk);
    }
    return data;
}

QString randomTag() {
    return QUuid::createUuid().toString(QUuid::Id128).left(8);
}

bool isSafeZipEntryName(const QString &entryName) {
    if (entryName.isEmpty() || entryName.startsWith('/') || entryName.startsWith('\\')) return false;
    if (entryName.contains("..")) return false;
    if (entryName.contains('\0')) return false;
    return true;
}

} // namespace

SubtitleFetcher::SubtitleFetcher(QObject *parent) : QObject(parent) {
    m_nam.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
}

SubtitleFetcher::~SubtitleFetcher() {
    cancel();
}

void SubtitleFetcher::cancel() {
    ++m_runId;
    m_pendingRequests = 0;
    m_results.clear();
    m_warnings.clear();
    m_wyzieNeedsResolve = false;
    m_wyzieStarted = false;
    m_wyzieApiKey.clear();
    m_lang.clear();
    const auto replies = m_activeReplies;
    m_activeReplies.clear();
    for (const auto &r : replies) {
        if (r) {
            r->disconnect(this);
            r->abort();
            r->deleteLater();
        }
    }
}

void SubtitleFetcher::trackReply(QNetworkReply *reply) {
    if (!reply) return;
    m_activeReplies.append(reply);
    connect(reply, &QObject::destroyed, this, [this, reply]() {
        m_activeReplies.removeAll(reply);
    });
}

QNetworkRequest SubtitleFetcher::makeRequest(const QUrl &url, int timeoutMs) {
    QNetworkRequest req(url);
    req.setRawHeader("User-Agent", kUserAgent);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(timeoutMs);
    return req;
}

bool SubtitleFetcher::isAllowedUrl(const QString &url) {
    QUrl qurl(url);
    if (!qurl.isValid()) return false;
    const QString scheme = qurl.scheme().toLower();
    if (scheme != "https" && scheme != "http") return false;
    const QString host = qurl.host().toLower();
    static const QStringList kAllowed = {
        "yts-subs.com", "yifysubtitles.org", "yts.mx",
        "subdl.com", "dl.subdl.com", "api.subdl.com",
        "sub.wyzie.io", "wyzie.io", "sub.wyzie.ru", "wyzie.ru",
        "shooter.cn", "www.shooter.cn"
    };
    for (const QString &d : kAllowed) {
        if (host == d || host.endsWith("." + d)) return true;
    }
    return false;
}

QString SubtitleFetcher::languageCode(const QString &lang) {
    static const QMap<QString, QString> kMap = {
        {"english", "en"}, {"spanish", "es"}, {"french", "fr"}, {"german", "de"},
        {"italian", "it"}, {"portuguese", "pt"}, {"russian", "ru"}, {"chinese", "zh"},
        {"japanese", "ja"}, {"korean", "ko"}, {"arabic", "ar"}, {"bengali", "bn"},
        {"hindi", "hi"}, {"turkish", "tr"}, {"dutch", "nl"}, {"polish", "pl"}
    };
    const QString lower = lang.trimmed().toLower();
    return kMap.value(lower, lower);
}

QString SubtitleFetcher::cleanTitle(const QString &text) {
    if (text.isEmpty()) return {};
    QString name = text;
    static const QRegularExpression kBrackets(R"([\(\[\{].*?[\)\]\}])");
    static const QRegularExpression kSep(R"([\._])");
    name.replace(kBrackets, " ");
    name.replace(kSep, " ");
    static const QStringList kTags = {
        R"(\b720p\b)", R"(\b1080p\b)", R"(\b2160p\b)", R"(\b4k\b)", R"(\bbluray\b)", R"(\bbrrip\b)",
        R"(\bweb-dl\b)", R"(\bwebdl\b)", R"(\bwebrip\b)", R"(\bx264\b)", R"(\bx265\b)", R"(\bh264\b)",
        R"(\bh265\b)", R"(\bhevc\b)", R"(\bav1\b)", R"(\b10bit\b)", R"(\bhdr10?\b)", R"(\bdv\b)",
        R"(\bremastered\b)", R"(\bextended\b)", R"(\bmkvcage\b)", R"(\brarbg\b)", R"(\byts\b)",
        R"(\byify\b)", R"(\baac\b)", R"(\bdts\b)", R"(\batmos\b)", R"(\bddp5\b)"
    };
    for (const QString &tag : kTags) {
        QRegularExpression re(tag, QRegularExpression::CaseInsensitiveOption);
        auto m = re.match(name);
        if (m.hasMatch()) {
            name = name.left(m.capturedStart());
        }
    }
    static const QRegularExpression kSpaces(R"(\s+)");
    name.replace(kSpaces, " ");
    while (name.endsWith('-') || name.endsWith(' ')) {
        name.chop(1);
    }
    return name.trimmed();
}

QString SubtitleFetcher::stripYear(const QString &text, QString *yearOut) {
    if (yearOut) yearOut->clear();
    QString trimmed = text.trimmed();
    static const QRegularExpression kYear(R"((?:^|\s)((?:19|20)\d{2})(?:\s|$))");
    auto it = kYear.globalMatch(trimmed);
    QRegularExpressionMatch lastMatch;
    while (it.hasNext()) {
        lastMatch = it.next();
    }
    if (!lastMatch.hasMatch()) return trimmed;
    const QString year = lastMatch.captured(1);
    QString without = trimmed;
    without.remove(lastMatch.capturedStart(1), year.size());
    static const QRegularExpression kSpaces(R"(\s+)");
    without.replace(kSpaces, " ");
    without = without.trimmed();
    // Preserve year-only titles such as "1917"
    if (without.isEmpty()) return trimmed;
    const int y = year.toInt();
    if (yearOut && y >= 1900 && y <= 2030) *yearOut = year;
    return without;
}

QString SubtitleFetcher::extractImdbId(const QString &text) {
    static const QRegularExpression kImdb(R"(\b(tt\d{7,8})\b)");
    const auto m = kImdb.match(text);
    return m.hasMatch() ? m.captured(1) : QString();
}

QString SubtitleFetcher::pickBestYtsMoviePath(const QString &searchHtml, const QString &preferredTitle) {
    const QString target = stripYear(cleanTitle(preferredTitle)).toLower();
    static const QRegularExpression kBlock(R"(<div class=[\"']media-body[\"'][^>]*>(.*?)</div>)",
                                           QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression kHref(R"(href=[\"'](/movie-imdb/tt\d+)[\"'])");
    static const QRegularExpression kH3(R"(<h3[^>]*>(.*?)</h3>)",
                                        QRegularExpression::DotMatchesEverythingOption);

    QString firstMatch;
    auto it = kBlock.globalMatch(searchHtml);
    while (it.hasNext()) {
        const QString block = it.next().captured(1);
        const auto hm = kHref.match(block);
        if (!hm.hasMatch()) continue;
        const QString path = hm.captured(1);
        if (firstMatch.isEmpty()) firstMatch = path;
        if (!target.isEmpty()) {
            const auto tm = kH3.match(block);
            if (tm.hasMatch()) {
                const QString cand = stripHtml(tm.captured(1)).toLower();
                if (cand == target) return path;
            }
        }
    }
    if (!firstMatch.isEmpty()) return firstMatch;

    const auto fallback = kHref.match(searchHtml);
    return fallback.hasMatch() ? fallback.captured(1) : QString();
}

QString SubtitleFetcher::formatHttpWarning(const QString &provider, QNetworkReply *reply) {
    if (!reply) return QString("%1: request failed").arg(provider);
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 401 || status == 403) {
        return QString("%1: HTTP %2 (check API key in Preferences F5)").arg(provider).arg(status);
    }
    if (status > 0) {
        return QString("%1: HTTP %2").arg(provider).arg(status);
    }
    if (reply->error() == QNetworkReply::OperationCanceledError) {
        return QString("%1: timeout").arg(provider);
    }
    return QString("%1: network error").arg(provider);
}

QString SubtitleFetcher::stripHtml(const QString &text) {
    QString out = text;
    static const QRegularExpression kHtml(R"(<[^>]+>)");
    out.remove(kHtml);
    return out.trimmed();
}

QString SubtitleFetcher::detectSubtitleExtension(const QByteArray &data, const QString &defaultExt) {
    const QString prefix = QString::fromUtf8(data.left(1024));
    if (prefix.contains("[Script Info]")) return ".ass";
    if (prefix.trimmed().startsWith("WEBVTT")) return ".vtt";
    return defaultExt;
}

bool SubtitleFetcher::isSubtitleFilename(const QString &name) {
    const QString l = name.toLower();
    return l.endsWith(".srt") || l.endsWith(".ass") || l.endsWith(".ssa") ||
           l.endsWith(".vtt") || l.endsWith(".sub");
}

QString SubtitleFetcher::computeShooterHash(const QString &filePath) {
    QFile f(filePath);
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) return {};
    const qint64 size = f.size();
    if (size < 8192) return {};
    const qint64 offsets[4] = {4096, (size / 3) * 2, size / 3, size - 8192};
    QStringList hashes;
    for (qint64 off : offsets) {
        if (!f.seek(off)) return {};
        const QByteArray chunk = f.read(4096);
        hashes.append(QString::fromLatin1(QCryptographicHash::hash(chunk, QCryptographicHash::Md5).toHex()));
    }
    return hashes.join(';');
}

QString SubtitleFetcher::extractFirstSubtitleFromZip(const QByteArray &zipData,
                                                     const QString &outDir,
                                                     const QString &prefix,
                                                     QString *errorOut) {
    const auto *bytes = reinterpret_cast<const uchar*>(zipData.constData());
    const qsizetype total = zipData.size();
    if (total < 22) {
        if (errorOut) *errorOut = "Invalid ZIP archive (too short)";
        return {};
    }

    // Locate End of Central Directory (EOCD) record (signature 0x06054b50)
    qsizetype eocdPos = -1;
    const qsizetype searchStart = qMax<qsizetype>(0, total - 65557);
    for (qsizetype i = total - 22; i >= searchStart; --i) {
        if (readLe32(bytes + i) == 0x06054b50u) {
            eocdPos = i;
            break;
        }
    }
    if (eocdPos < 0) {
        if (errorOut) *errorOut = "Not a valid ZIP archive";
        return {};
    }

    const uint16_t entryCount = readLe16(bytes + eocdPos + 10);
    const uint32_t cdOffset = readLe32(bytes + eocdPos + 16);
    if (static_cast<qsizetype>(cdOffset) >= total) {
        if (errorOut) *errorOut = "Corrupt ZIP central directory";
        return {};
    }

    qsizetype pos = cdOffset;
    for (uint16_t i = 0; i < entryCount && pos + 46 <= total; ++i) {
        if (readLe32(bytes + pos) != 0x02014b50u) break;

        const uint16_t method = readLe16(bytes + pos + 10);
        const uint32_t compSize = readLe32(bytes + pos + 20);
        const uint32_t uncompSize = readLe32(bytes + pos + 24);
        const uint16_t nameLen = readLe16(bytes + pos + 28);
        const uint16_t extraLen = readLe16(bytes + pos + 30);
        const uint16_t commentLen = readLe16(bytes + pos + 32);
        const uint32_t localHeaderOff = readLe32(bytes + pos + 42);

        if (pos + 46 + nameLen > total) break;
        const QString entryName = QString::fromUtf8(reinterpret_cast<const char*>(bytes + pos + 46), nameLen);
        pos += 46 + nameLen + extraLen + commentLen;

        if (!isSafeZipEntryName(entryName) || !isSubtitleFilename(entryName)) continue;
        if (uncompSize > static_cast<uint32_t>(kMaxDownloadBytes)) continue;
        if (static_cast<qsizetype>(localHeaderOff) + 30 > total) continue;
        if (readLe32(bytes + localHeaderOff) != 0x04034b50u) continue;

        const uint16_t lhNameLen = readLe16(bytes + localHeaderOff + 26);
        const uint16_t lhExtraLen = readLe16(bytes + localHeaderOff + 28);
        const qsizetype dataOff = static_cast<qsizetype>(localHeaderOff) + 30 + lhNameLen + lhExtraLen;
        if (dataOff + static_cast<qsizetype>(compSize) > total) continue;

        QByteArray extracted;
        if (method == 0) {
            if (compSize > static_cast<uint32_t>(kMaxDownloadBytes)) continue;
            extracted = QByteArray(reinterpret_cast<const char*>(bytes + dataOff), static_cast<qsizetype>(compSize));
        } else if (method == 8) {
            if (!inflateRaw(bytes + dataOff, compSize, kMaxDownloadBytes, extracted)) {
                continue;
            }
        } else {
            continue;
        }

        QDir().mkpath(outDir);
        const QString baseName = QFileInfo(entryName).fileName();
        const QString target = QDir(outDir).filePath(QString("%1_%2_%3").arg(prefix, randomTag(), baseName));
        QFile out(target);
        if (!out.open(QIODevice::WriteOnly)) {
            if (errorOut) *errorOut = "Could not write extracted subtitle file";
            return {};
        }
        out.write(extracted);
        out.close();
        return target;
    }

    if (errorOut) *errorOut = "No supported subtitle file found in ZIP archive";
    return {};
}

QString SubtitleFetcher::savePayload(const QByteArray &data,
                                     const QString &outDir,
                                     const QString &prefix,
                                     bool allowDirectFallback,
                                     QString *errorOut) {
    QDir().mkpath(outDir);
    if (data.size() >= 4 && readLe32(reinterpret_cast<const uchar*>(data.constData())) == 0x04034b50u) {
        return extractFirstSubtitleFromZip(data, outDir, prefix, errorOut);
    }
    if (!allowDirectFallback) {
        if (errorOut) *errorOut = "Expected a ZIP subtitle archive";
        return {};
    }
    const QString ext = detectSubtitleExtension(data, ".srt");
    const QString outFile = QDir(outDir).filePath(QString("%1_%2%3").arg(prefix, randomTag(), ext));
    QFile f(outFile);
    if (!f.open(QIODevice::WriteOnly)) {
        if (errorOut) *errorOut = "Could not save subtitle file";
        return {};
    }
    f.write(data);
    f.close();
    return outFile;
}

QList<SubtitleResult> SubtitleFetcher::scanLocalFolder(const QString &curFile) {
    QList<SubtitleResult> out;
    if (curFile.isEmpty() || !QFileInfo::exists(curFile)) return out;
    QFileInfo fi(curFile);
    QDir dir = fi.dir();
    const QStringList exts = {"*.srt", "*.ass", "*.ssa", "*.vtt", "*.sub"};
    QStringList candidates;
    for (const QString &f : dir.entryList(exts, QDir::Files)) {
        candidates.append(dir.filePath(f));
    }
    static const QStringList subDirs = {
        QStringLiteral("Subs"), QStringLiteral("Subtitles"),
        QStringLiteral("subs"), QStringLiteral("subtitles")
    };
    for (const QString &subName : subDirs) {
        if (dir.exists(subName)) {
            QDir subDir(dir.filePath(subName));
            for (const QString &f : subDir.entryList(exts, QDir::Files)) {
                candidates.append(subDir.filePath(f));
            }
        }
    }
    for (const QString &p : candidates) {
        QFileInfo sfi(p);
        QString lang = sfi.completeBaseName().section('.', -1);
        if (lang.size() != 2 && lang.size() != 3) lang = "Local";
        SubtitleResult r;
        r.id = "local:" + p;
        r.title = dir.relativeFilePath(p);
        r.lang = lang;
        r.provider = "Local Folder";
        r.rating = QString("%1 KB").arg(sfi.size() / 1024);
        r.uploader = "Local Disk";
        r.url = p;
        r.format = sfi.suffix().toUpper();
        out.append(r);
    }
    return out;
}

void SubtitleFetcher::maybeTriggerWyzie(uint64_t runId, const QString &imdbId) {
    if (runId != m_runId || !m_wyzieNeedsResolve || m_wyzieStarted) return;
    if (imdbId.isEmpty() || m_wyzieApiKey.isEmpty()) return;
    m_wyzieStarted = true;
    startWyzieSearch(runId, imdbId, m_wyzieApiKey, m_lang);
}

void SubtitleFetcher::finishSearchIfDone(uint64_t runId) {
    if (runId != m_runId) return;
    if (m_pendingRequests <= 0) {
        if (m_wyzieNeedsResolve && !m_wyzieStarted) {
            m_warnings.append("Wyzie: could not resolve IMDb ID (try an ID like tt0133093)");
        }
        const auto warnings = m_warnings;
        const auto results = m_results;
        if (!warnings.isEmpty()) emit searchWarnings(runId, warnings);
        emit searchFinished(runId, results);
    }
}

uint64_t SubtitleFetcher::search(const QString &query,
                                 const QString &provider,
                                 const QString &lang,
                                 const QString &filePath,
                                 const QString &subdlApiKey,
                                 const QString &wyzieApiKey) {
    cancel();
    const uint64_t runId = m_runId;
    m_results.clear();
    m_warnings.clear();
    m_pendingRequests = 0;

    const QString cleanSubdlKey = subdlApiKey.trimmed();
    const QString cleanWyzieKey = wyzieApiKey.trimmed();
    m_wyzieApiKey = cleanWyzieKey;
    m_lang = lang;

    QString q = query.trimmed();
    if (q.isEmpty() && !filePath.isEmpty()) {
        q = QFileInfo(filePath).completeBaseName();
    }

    const QString directImdb = extractImdbId(q);
    static const QRegularExpression kNumericId(R"(^\d{1,10}$)");
    const bool hasDirectWyzieId = !directImdb.isEmpty() || kNumericId.match(q).hasMatch();

    if ((provider == "all" || provider == "local") && !filePath.isEmpty()) {
        m_results.append(scanLocalFolder(filePath));
    }

    const bool wantSubdl = (provider == "all" || provider == "subdl");
    const bool wantWyzie = (provider == "all" || provider == "wyzie");
    const bool wantYts = (provider == "all" || provider == "yts");
    const bool wantShooter = (provider == "all" || provider == "shooter") && !filePath.isEmpty();

    if (wantWyzie) {
        if (cleanWyzieKey.isEmpty()) {
            if (provider == "wyzie") {
                m_warnings.append("Wyzie: API key not set (Preferences F5 → Subtitles)");
            }
        } else if (hasDirectWyzieId) {
            m_wyzieStarted = true;
            startWyzieSearch(runId, !directImdb.isEmpty() ? directImdb : q, cleanWyzieKey, lang);
        } else {
            m_wyzieNeedsResolve = true;
            if (provider == "wyzie") {
                // Wyzie requires an IMDb/TMDb ID; resolve it via SubDL (if configured) or YTS
                if (!cleanSubdlKey.isEmpty()) {
                    startSubdlSearch(runId, q, cleanSubdlKey, lang, /*resolveOnly=*/true);
                } else {
                    startYtsSearch(runId, q, lang, /*retryNoYear=*/false, /*resolveOnly=*/true);
                }
            }
        }
    }

    if (wantSubdl) {
        if (cleanSubdlKey.isEmpty()) {
            if (provider == "subdl") {
                m_warnings.append("SubDL: API key not set (Preferences F5 → Subtitles)");
            }
        } else {
            startSubdlSearch(runId, q, cleanSubdlKey, lang);
        }
    }

    if (wantYts) {
        startYtsSearch(runId, q, lang, false);
    }

    if (wantShooter) {
        startShooterSearch(runId, filePath);
    }

    if (m_pendingRequests == 0) {
        finishSearchIfDone(runId);
    }
    return runId;
}

void SubtitleFetcher::startSubdlSearch(uint64_t runId, const QString &query, const QString &apiKey, const QString &lang, bool resolveOnly, bool retryNoYear) {
    const QString imdbId = extractImdbId(query);
    QString year;
    const QString cleaned = cleanTitle(query);
    const QString baseTitle = retryNoYear ? cleaned : stripYear(cleaned, &year);
    if (imdbId.isEmpty() && baseTitle.isEmpty()) return;

    QUrl url("https://api.subdl.com/api/v1/subtitles");
    QUrlQuery uq;
    uq.addQueryItem("api_key", apiKey.trimmed());
    if (!imdbId.isEmpty()) {
        uq.addQueryItem("imdb_id", imdbId);
    } else {
        uq.addQueryItem("film_name", baseTitle);
        if (!year.isEmpty()) uq.addQueryItem("year", year);
    }
    uq.addQueryItem("subs_per_page", "30");
    if (lang != "all") uq.addQueryItem("languages", languageCode(lang).toUpper());
    url.setQuery(uq);

    QNetworkRequest req = makeRequest(url, 8000);

    ++m_pendingRequests;
    QNetworkReply *reply = m_nam.get(req);
    trackReply(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, runId, query, apiKey, lang, resolveOnly, retryNoYear, year, baseTitle]() {
        reply->deleteLater();
        if (runId != m_runId) return;
        --m_pendingRequests;
        if (reply->error() == QNetworkReply::NoError) {
            bool overflow = false;
            const QByteArray body = readReplyBounded(reply, kMaxHtmlBytes, &overflow);
            if (!overflow) {
                const QJsonDocument doc = QJsonDocument::fromJson(body);
                const QJsonObject obj = doc.object();
                if (obj.value("status").toBool()) {
                    const QJsonArray resArr = obj.value("results").toArray();
                    QString resolvedImdb;
                    if (!resArr.isEmpty()) {
                        resolvedImdb = resArr.first().toObject().value("imdb_id").toString();
                    }
                    const QJsonArray subs = obj.value("subtitles").toArray();
                    if (subs.isEmpty() && resolvedImdb.isEmpty() && !year.isEmpty() && !retryNoYear) {
                        startSubdlSearch(runId, query, apiKey, lang, resolveOnly, /*retryNoYear=*/true);
                        return;
                    }
                    if (!resolveOnly) {
                        for (const QJsonValue &v : subs) {
                            const QJsonObject sub = v.toObject();
                            QString subUrl = sub.value("url").toString();
                            if (!subUrl.isEmpty() && !subUrl.startsWith("http")) {
                                subUrl = "https://dl.subdl.com" + subUrl;
                            }
                            SubtitleResult r;
                            r.id = "subdl:" + subUrl;
                            r.title = sub.value("release_name").toString(sub.value("name").toString(baseTitle));
                            r.lang = sub.value("lang").toString(sub.value("language").toString("en"));
                            r.provider = "SubDL";
                            r.rating = sub.contains("rating") ? sub.value("rating").toVariant().toString() : "SubDL";
                            r.uploader = sub.value("author").toString("SubDL");
                            r.url = subUrl;
                            r.format = "SRT / ZIP";
                            m_results.append(r);
                        }
                    }
                    if (!resolvedImdb.isEmpty()) {
                        maybeTriggerWyzie(runId, resolvedImdb);
                    }
                } else if (!resolveOnly) {
                    const QString errMsg = obj.value("message").toString(obj.value("error").toString());
                    if (!errMsg.isEmpty()) {
                        m_warnings.append(QString("SubDL: %1").arg(errMsg));
                    }
                }
            }
        } else if (!resolveOnly) {
            m_warnings.append(formatHttpWarning("SubDL", reply));
        }
        finishSearchIfDone(runId);
    });
}

void SubtitleFetcher::startWyzieSearch(uint64_t runId, const QString &idOrQuery, const QString &apiKey, const QString &lang) {
    const QString targetId = idOrQuery.trimmed();
    if (targetId.isEmpty()) return;

    QUrl url("https://sub.wyzie.io/search");
    QUrlQuery uq;
    uq.addQueryItem("id", targetId);
    if (!apiKey.isEmpty()) uq.addQueryItem("key", apiKey.trimmed());
    if (lang != "all") uq.addQueryItem("language", languageCode(lang));
    url.setQuery(uq);

    QNetworkRequest req = makeRequest(url, 8000);

    ++m_pendingRequests;
    QNetworkReply *reply = m_nam.get(req);
    trackReply(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, runId, targetId]() {
        reply->deleteLater();
        if (runId != m_runId) return;
        --m_pendingRequests;
        if (reply->error() == QNetworkReply::NoError) {
            bool overflow = false;
            const QByteArray body = readReplyBounded(reply, kMaxHtmlBytes, &overflow);
            if (!overflow) {
                const QJsonDocument doc = QJsonDocument::fromJson(body);
                const QJsonArray items = doc.isArray() ? doc.array() : doc.object().value("subtitles").toArray();
                for (const QJsonValue &v : items) {
                    const QJsonObject item = v.toObject();
                    const QString dlUrl = item.value("url").toString(
                        item.value("link").toString(item.value("download").toString()));
                    if (dlUrl.isEmpty()) continue;
                    QString title = item.value("fileName").toString();
                    if (title.isEmpty()) {
                        const QString media = item.value("media").toString();
                        const QString rel = item.value("release").toString();
                        title = (!media.isEmpty() && !rel.isEmpty()) ? QString("%1 - %2").arg(media, rel)
                                                                     : (rel.isEmpty() ? item.value("name").toString(item.value("display").toString(targetId)) : rel);
                    }
                    QString rating = "Wyzie";
                    if (item.contains("downloadCount") && item.value("downloadCount").toInt() > 0) {
                        rating = QString("%1 dl").arg(item.value("downloadCount").toInt());
                    } else if (item.contains("rating")) {
                        rating = item.value("rating").toVariant().toString();
                    }
                    SubtitleResult r;
                    r.id = "wyzie:" + dlUrl;
                    r.title = title;
                    r.lang = item.value("display").toString(item.value("language").toString(item.value("lang").toString("en")));
                    r.provider = "Wyzie Subs";
                    r.rating = rating;
                    r.uploader = item.value("source").toString(item.value("author").toString("Wyzie"));
                    r.url = dlUrl;
                    r.format = item.value("format").toString("SRT").toUpper();
                    m_results.append(r);
                }
            }
        } else {
            m_warnings.append(formatHttpWarning("Wyzie", reply));
        }
        finishSearchIfDone(runId);
    });
}

void SubtitleFetcher::startYtsSearch(uint64_t runId, const QString &query, const QString &lang, bool retryNoYear, bool resolveOnly) {
    const QString directImdb = extractImdbId(query);
    if (!directImdb.isEmpty()) {
        if (resolveOnly) {
            maybeTriggerWyzie(runId, directImdb);
            finishSearchIfDone(runId);
        } else {
            startYtsMovieFetch(runId, "/movie-imdb/" + directImdb, lang);
        }
        return;
    }

    const QString cleaned = cleanTitle(query);
    const QString effectiveQuery = retryNoYear ? stripYear(cleaned) : cleaned;
    if (effectiveQuery.isEmpty()) return;

    const QString encoded = QString::fromUtf8(QUrl::toPercentEncoding(effectiveQuery));
    const QUrl url("https://yts-subs.com/search/" + encoded);

    ++m_pendingRequests;
    QNetworkReply *reply = m_nam.get(makeRequest(url, 8000));
    trackReply(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, runId, query, cleaned, effectiveQuery, lang, retryNoYear, resolveOnly]() {
        reply->deleteLater();
        if (runId != m_runId) return;
        --m_pendingRequests;
        if (reply->error() == QNetworkReply::NoError) {
            bool overflow = false;
            const QString html = QString::fromUtf8(readReplyBounded(reply, kMaxHtmlBytes, &overflow));
            if (!overflow) {
                const QString moviePath = pickBestYtsMoviePath(html, effectiveQuery);
                if (!moviePath.isEmpty()) {
                    const QString imdbId = extractImdbId(moviePath);
                    if (!imdbId.isEmpty()) {
                        maybeTriggerWyzie(runId, imdbId);
                    }
                    if (!resolveOnly) {
                        startYtsMovieFetch(runId, moviePath, lang);
                    }
                    finishSearchIfDone(runId);
                    return;
                }
                if (!retryNoYear) {
                    const QString noYear = stripYear(cleaned);
                    if (!noYear.isEmpty() && noYear != effectiveQuery) {
                        startYtsSearch(runId, noYear, lang, /*retryNoYear=*/true, resolveOnly);
                        return;
                    }
                }
            }
        } else if (!resolveOnly) {
            m_warnings.append(formatHttpWarning("YTS", reply));
        }
        finishSearchIfDone(runId);
    });
}

void SubtitleFetcher::startYtsMovieFetch(uint64_t runId, const QString &moviePath, const QString &lang) {
    const QUrl url("https://yts-subs.com" + moviePath);
    ++m_pendingRequests;
    QNetworkReply *reply = m_nam.get(makeRequest(url, 8000));
    trackReply(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, runId, lang]() {
        reply->deleteLater();
        if (runId != m_runId) return;
        --m_pendingRequests;
        if (reply->error() == QNetworkReply::NoError) {
            bool overflow = false;
            const QString html = QString::fromUtf8(readReplyBounded(reply, kMaxHtmlBytes, &overflow));
            if (!overflow) {
                static const QRegularExpression kRow(R"(<tr[^>]*>(.*?)</tr>)", QRegularExpression::DotMatchesEverythingOption);
                static const QRegularExpression kTd(R"(<td[^>]*>(.*?)</td>)", QRegularExpression::DotMatchesEverythingOption);
                static const QRegularExpression kLink(R"(href=[\"'](/subtitles/[^\"]+)[\"'])");
                auto it = kRow.globalMatch(html);
                while (it.hasNext()) {
                    const QString row = it.next().captured(1);
                    QStringList tds;
                    auto tdIt = kTd.globalMatch(row);
                    while (tdIt.hasNext()) tds.append(tdIt.next().captured(1));
                    if (tds.size() < 4) continue;
                    const auto lm = kLink.match(row);
                    if (!lm.hasMatch()) continue;
                    const QString subPath = lm.captured(1);
                    const QString rLang = stripHtml(tds[1]);
                    if (lang != "all" && !rLang.toLower().contains(lang.toLower())) continue;
                    const QString rTitle = stripHtml(tds[2]);
                    SubtitleResult r;
                    r.id = "yts:" + subPath;
                    r.title = rTitle.isEmpty() ? QFileInfo(subPath).fileName() : rTitle;
                    r.lang = rLang;
                    r.provider = "YTS Subtitles";
                    r.rating = stripHtml(tds[0]);
                    r.uploader = stripHtml(tds[3]);
                    r.url = "https://yts-subs.com" + subPath;
                    r.format = "SRT / ZIP";
                    m_results.append(r);
                }
            }
        }
        finishSearchIfDone(runId);
    });
}

void SubtitleFetcher::startShooterSearch(uint64_t runId, const QString &filePath) {
    const QString fhash = computeShooterHash(filePath);
    if (fhash.isEmpty()) return;

    QUrlQuery post;
    post.addQueryItem("filehash", fhash);
    post.addQueryItem("pathinfo", QFileInfo(filePath).fileName());
    post.addQueryItem("format", "json");

    QNetworkRequest req = makeRequest(QUrl("https://www.shooter.cn/api/subapi.php"), 8000);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");

    ++m_pendingRequests;
    QNetworkReply *reply = m_nam.post(req, post.toString(QUrl::FullyEncoded).toUtf8());
    trackReply(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, runId, filePath]() {
        reply->deleteLater();
        if (runId != m_runId) return;
        --m_pendingRequests;
        if (reply->error() == QNetworkReply::NoError) {
            bool overflow = false;
            const QByteArray body = readReplyBounded(reply, kMaxHtmlBytes, &overflow);
            if (!overflow) {
                const QJsonDocument doc = QJsonDocument::fromJson(body);
                if (doc.isArray()) {
                    const QJsonArray arr = doc.array();
                    for (int i = 0; i < arr.size(); ++i) {
                        const QJsonArray files = arr[i].toObject().value("Files").toArray();
                        for (int j = 0; j < files.size(); ++j) {
                            const QJsonObject f = files[j].toObject();
                            const QString link = f.value("Link").toString();
                            if (link.isEmpty()) continue;
                            SubtitleResult r;
                            r.id = "shooter:" + link;
                            r.title = QString("Shooter #%1-%2 (%3)").arg(i + 1).arg(j + 1).arg(QFileInfo(filePath).fileName());
                            r.lang = "zh / en";
                            r.provider = "Shooter (Hash)";
                            r.rating = "Hash Match";
                            r.uploader = "Shooter.cn";
                            r.url = link;
                            r.format = f.value("Ext").toString("srt").toUpper();
                            m_results.append(r);
                        }
                    }
                }
            }
        }
        finishSearchIfDone(runId);
    });
}

uint64_t SubtitleFetcher::download(const QString &target,
                                   const QString &outDir,
                                   const QString &subdlApiKey,
                                   const QString &wyzieApiKey) {
    Q_UNUSED(subdlApiKey);
    Q_UNUSED(wyzieApiKey);
    cancel();
    const uint64_t runId = m_runId;
    const QString t = target.trimmed();
    QDir().mkpath(outDir);

    if (t.startsWith("local:")) {
        const QString p = t.mid(6);
        emit downloadFinished(runId, QFile::exists(p), p, QFile::exists(p) ? QString() : "Local subtitle not found");
        return runId;
    }

    QString urlStr;
    QString prefix = "sub";
    bool isYtsPage = false;
    bool allowDirect = true;

    if (t.startsWith("subdl:")) {
        urlStr = t.mid(6);
        prefix = "subdl";
    } else if (t.startsWith("wyzie:")) {
        urlStr = t.mid(6);
        prefix = "wyzie";
    } else if (t.startsWith("yts:") || t.contains("yts-subs.com")) {
        urlStr = t.startsWith("yts:") ? t.mid(4) : t;
        if (!urlStr.startsWith("http")) urlStr = "https://yts-subs.com" + urlStr;
        prefix = "yts";
        isYtsPage = true;
        allowDirect = false;
    } else if (t.startsWith("shooter:")) {
        urlStr = t.mid(8);
        prefix = "shooter";
    } else {
        emit downloadFinished(runId, false, {}, "Unsupported subtitle provider");
        return runId;
    }

    if (!isAllowedUrl(urlStr)) {
        emit downloadFinished(runId, false, {}, "Rejected disallowed subtitle URL");
        return runId;
    }

    QNetworkReply *reply = m_nam.get(makeRequest(QUrl(urlStr), 12000));
    trackReply(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, runId, outDir, prefix, isYtsPage, allowDirect]() {
        reply->deleteLater();
        if (runId != m_runId) return;
        if (reply->error() != QNetworkReply::NoError) {
            emit downloadFinished(runId, false, {}, reply->errorString());
            return;
        }
        const QUrl finalUrl = reply->url();
        if (!isAllowedUrl(finalUrl.toString())) {
            emit downloadFinished(runId, false, {}, "Redirected to disallowed subtitle host");
            return;
        }

        bool overflow = false;
        const QByteArray body = readReplyBounded(reply, isYtsPage ? kMaxHtmlBytes : kMaxDownloadBytes, &overflow);
        if (overflow) {
            emit downloadFinished(runId, false, {}, "Subtitle download exceeded size limit");
            return;
        }

        if (!isYtsPage) {
            QString err;
            const QString saved = savePayload(body, outDir, prefix, allowDirect, &err);
            emit downloadFinished(runId, !saved.isEmpty(), saved, err);
            return;
        }

        // YTS HTML page -> decode base64 data-link -> fetch ZIP
        static const QRegularExpression kDataLink(R"(data-link=[\"']([A-Za-z0-9+/=]+)[\"'])");
        const auto m = kDataLink.match(QString::fromUtf8(body));
        if (!m.hasMatch()) {
            emit downloadFinished(runId, false, {}, "YTS download link not found");
            return;
        }
        const QString zipUrl = QString::fromUtf8(QByteArray::fromBase64(m.captured(1).toLatin1()));
        if (!isAllowedUrl(zipUrl)) {
            emit downloadFinished(runId, false, {}, "Rejected unverified YTS download URL");
            return;
        }
        QNetworkReply *zreply = m_nam.get(makeRequest(QUrl(zipUrl), 12000));
        trackReply(zreply);
        connect(zreply, &QNetworkReply::finished, this, [this, zreply, runId, outDir, prefix]() {
            zreply->deleteLater();
            if (runId != m_runId) return;
            if (zreply->error() != QNetworkReply::NoError) {
                emit downloadFinished(runId, false, {}, zreply->errorString());
                return;
            }
            if (!isAllowedUrl(zreply->url().toString())) {
                emit downloadFinished(runId, false, {}, "Redirected to disallowed YTS host");
                return;
            }
            bool zOverflow = false;
            const QByteArray zdata = readReplyBounded(zreply, kMaxDownloadBytes, &zOverflow);
            if (zOverflow) {
                emit downloadFinished(runId, false, {}, "Subtitle archive exceeded size limit");
                return;
            }
            QString err;
            const QString saved = savePayload(zdata, outDir, prefix, false, &err);
            emit downloadFinished(runId, !saved.isEmpty(), saved, err);
        });
    });
    return runId;
}
