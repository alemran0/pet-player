#pragma once

#include <QByteArray>
#include <QList>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QString>
#include <cstdint>

struct SubtitleResult {
    QString id;
    QString title;
    QString lang;
    QString provider;
    QString rating;
    QString uploader;
    QString url;
    QString format;
};

class SubtitleFetcher : public QObject {
    Q_OBJECT
public:
    explicit SubtitleFetcher(QObject *parent = nullptr);
    ~SubtitleFetcher() override;

    uint64_t search(const QString &query,
                    const QString &provider,
                    const QString &lang,
                    const QString &filePath,
                    const QString &subdlApiKey,
                    const QString &wyzieApiKey);

    uint64_t download(const QString &target,
                      const QString &outDir,
                      const QString &subdlApiKey,
                      const QString &wyzieApiKey);

    void cancel();

    // Pure helpers (also exercised by automated C++ tests)
    static QList<SubtitleResult> scanLocalFolder(const QString &curFile);
    static bool isAllowedUrl(const QString &url);
    static QString cleanTitle(const QString &text);
    static QString stripYear(const QString &text, QString *yearOut = nullptr);
    static QString extractImdbId(const QString &text);
    static QString pickBestYtsMoviePath(const QString &searchHtml, const QString &preferredTitle);
    static QString detectSubtitleExtension(const QByteArray &data, const QString &defaultExt = ".srt");
    static QString computeShooterHash(const QString &filePath);
    static QString extractFirstSubtitleFromZip(const QByteArray &zipData,
                                               const QString &outDir,
                                               const QString &prefix,
                                               QString *errorOut = nullptr);

signals:
    void searchWarnings(uint64_t runId, const QStringList &warnings);
    void searchFinished(uint64_t runId, const QList<SubtitleResult> &results);
    void downloadFinished(uint64_t runId, bool success, const QString &path, const QString &error);

private:
    static QString languageCode(const QString &lang);
    static QString stripHtml(const QString &text);
    static QString formatHttpWarning(const QString &provider, QNetworkReply *reply);
    static QNetworkRequest makeRequest(const QUrl &url, int timeoutMs);
    static bool isSubtitleFilename(const QString &name);
    static QString savePayload(const QByteArray &data,
                               const QString &outDir,
                               const QString &prefix,
                               bool allowDirectFallback,
                               QString *errorOut);

    void trackReply(QNetworkReply *reply);
    void maybeTriggerWyzie(uint64_t runId, const QString &imdbId);
    void finishSearchIfDone(uint64_t runId);
    void startYtsSearch(uint64_t runId, const QString &query, const QString &lang, bool retryNoYear, bool resolveOnly = false);
    void startYtsMovieFetch(uint64_t runId, const QString &moviePath, const QString &lang);
    void startSubdlSearch(uint64_t runId, const QString &query, const QString &apiKey, const QString &lang, bool resolveOnly = false, bool retryNoYear = false);
    void startWyzieSearch(uint64_t runId, const QString &idOrQuery, const QString &apiKey, const QString &lang);
    void startShooterSearch(uint64_t runId, const QString &filePath);

    QNetworkAccessManager m_nam;
    QList<QPointer<QNetworkReply>> m_activeReplies;
    uint64_t m_runId = 0;
    int m_pendingRequests = 0;
    QList<SubtitleResult> m_results;
    QStringList m_warnings;
    bool m_wyzieNeedsResolve = false;
    bool m_wyzieStarted = false;
    QString m_wyzieApiKey;
    QString m_lang;
};
