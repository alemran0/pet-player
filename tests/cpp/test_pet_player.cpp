#include <QApplication>
#include <QByteArray>
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <cstdio>
#include <zlib.h>

#include "ControlBar.h"
#include "M3uParser.h"
#include "MainWindow.h"
#include "PreferencesDialogF5.h"
#include "SubtitleFetcher.h"

static void putLe16(QByteArray &b, uint16_t v) {
    b.append(static_cast<char>(v & 0xFF));
    b.append(static_cast<char>((v >> 8) & 0xFF));
}
static void putLe32(QByteArray &b, uint32_t v) {
    b.append(static_cast<char>(v & 0xFF));
    b.append(static_cast<char>((v >> 8) & 0xFF));
    b.append(static_cast<char>((v >> 16) & 0xFF));
    b.append(static_cast<char>((v >> 24) & 0xFF));
}

static QByteArray buildTestZip(const QList<QPair<QString, QByteArray>> &entries, bool useDeflate) {
    QByteArray out;
    QByteArray cd;
    for (const auto &entry : entries) {
        const QByteArray name = entry.first.toUtf8();
        const QByteArray &raw = entry.second;
        QByteArray payload = raw;
        uint16_t method = 0;
        if (useDeflate) {
            z_stream zs{};
            if (deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) == Z_OK) {
                QByteArray comp(static_cast<qsizetype>(deflateBound(&zs, raw.size())), '\0');
                zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(raw.data()));
                zs.avail_in = static_cast<uInt>(raw.size());
                zs.next_out = reinterpret_cast<Bytef*>(comp.data());
                zs.avail_out = static_cast<uInt>(comp.size());
                if (deflate(&zs, Z_FINISH) == Z_STREAM_END) {
                    comp.resize(static_cast<qsizetype>(zs.total_out));
                    payload = comp;
                    method = 8;
                }
                deflateEnd(&zs);
            }
        }
        const uint32_t localOff = static_cast<uint32_t>(out.size());
        putLe32(out, 0x04034b50u);
        putLe16(out, 20); putLe16(out, 0); putLe16(out, method);
        putLe16(out, 0); putLe16(out, 0); putLe32(out, 0);
        putLe32(out, static_cast<uint32_t>(payload.size()));
        putLe32(out, static_cast<uint32_t>(raw.size()));
        putLe16(out, static_cast<uint16_t>(name.size()));
        putLe16(out, 0);
        out.append(name);
        out.append(payload);

        putLe32(cd, 0x02014b50u);
        putLe16(cd, 20); putLe16(cd, 20); putLe16(cd, 0); putLe16(cd, method);
        putLe16(cd, 0); putLe16(cd, 0); putLe32(cd, 0);
        putLe32(cd, static_cast<uint32_t>(payload.size()));
        putLe32(cd, static_cast<uint32_t>(raw.size()));
        putLe16(cd, static_cast<uint16_t>(name.size()));
        putLe16(cd, 0); putLe16(cd, 0); putLe16(cd, 0); putLe16(cd, 0);
        putLe32(cd, 0); putLe32(cd, localOff);
        cd.append(name);
    }
    const uint32_t cdOff = static_cast<uint32_t>(out.size());
    out.append(cd);
    putLe32(out, 0x06054b50u);
    putLe16(out, 0); putLe16(out, 0);
    putLe16(out, static_cast<uint16_t>(entries.size()));
    putLe16(out, static_cast<uint16_t>(entries.size()));
    putLe32(out, static_cast<uint32_t>(cd.size()));
    putLe32(out, cdOff);
    putLe16(out, 0);
    return out;
}

static bool sendRightClick(QWidget *w) {
    QPointF local = w->rect().center();
    QPointF global = w->mapToGlobal(local);
    QMouseEvent press(QEvent::MouseButtonPress, local, global, Qt::RightButton, Qt::RightButton, Qt::NoModifier);
    QApplication::sendEvent(w, &press);
    QMouseEvent rel(QEvent::MouseButtonRelease, local, global, Qt::RightButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(w, &rel);
    QContextMenuEvent ctx(QContextMenuEvent::Mouse, local.toPoint(), global.toPoint());
    QApplication::sendEvent(w, &ctx);
    return press.isAccepted() && rel.isAccepted() && ctx.isAccepted();
}

int main(int argc, char *argv[]) {
    // Isolate QSettings so automated tests never touch user preferences
    QTemporaryDir tmpCfg;
    if (tmpCfg.isValid()) {
        qputenv("XDG_CONFIG_HOME", tmpCfg.path().toUtf8());
    }
    qputenv("QT_QPA_PLATFORM", "offscreen");

    QApplication app(argc, argv);
    app.setApplicationName("Pet Player");
    app.setOrganizationName("PetPlayerLinux");

    // 1. ControlBar left/right click semantics & event consumption
    {
        ControlBar bar;
        bar.show();
        QApplication::processEvents();

        int prevRight = 0, nextRight = 0, menu3d = 0;
        QList<double> skips;
        QObject::connect(&bar, &ControlBar::prevClicked, [&]() { prevRight++; });
        QObject::connect(&bar, &ControlBar::nextClicked, [&]() { nextRight++; });
        QObject::connect(&bar, &ControlBar::skipRequested, [&](double s) { skips.append(s); });
        QObject::connect(&bar, &ControlBar::stereo3dMenuRequested, [&](const QPoint &) { menu3d++; });

        QPushButton *btnPrev = nullptr, *btnNext = nullptr, *btn3D = nullptr;
        for (auto *b : bar.findChildren<QPushButton*>()) {
            if (b->text() == "|<") btnPrev = b;
            if (b->text() == ">|") btnNext = b;
            if (b->text() == "3D") btn3D = b;
        }
        if (!btnPrev || !btnNext || !btn3D) {
            std::fprintf(stderr, "FAIL: missing ControlBar buttons\n");
            return 1;
        }

        btnPrev->click();
        btnNext->click();
        if (skips.size() != 2 || skips[0] != -10.0 || skips[1] != 10.0) {
            std::fprintf(stderr, "FAIL: unexpected skip deltas\n");
            return 2;
        }

        if (!sendRightClick(btnPrev) || !sendRightClick(btnNext) || !sendRightClick(btn3D)) {
            std::fprintf(stderr, "FAIL: right-click events were not fully consumed\n");
            return 3;
        }
        if (prevRight != 1 || nextRight != 1 || menu3d != 1) {
            std::fprintf(stderr, "FAIL: right-click signal count mismatch\n");
            return 4;
        }

        // Time label formatting (idle, normal playback, live stream)
        auto *lblTime = bar.findChild<QLabel*>("TimeLabel");
        if (!lblTime) {
            std::fprintf(stderr, "FAIL: missing TimeLabel\n");
            return 5;
        }
        bar.setTime(0, 0);
        if (lblTime->text() != "00:00 / 00:00" || lblTime->textFormat() != Qt::PlainText) {
            std::fprintf(stderr, "FAIL: idle time label mismatch: %s\n", lblTime->text().toUtf8().constData());
            return 6;
        }
        bar.setTime(3, 30);
        if (lblTime->text() != "00:03 / 00:30" || lblTime->textFormat() != Qt::PlainText) {
            std::fprintf(stderr, "FAIL: playing time label mismatch: %s\n", lblTime->text().toUtf8().constData());
            return 7;
        }
        bar.setTime(5, 0);
        if (!lblTime->text().contains("LIVE")) {
            std::fprintf(stderr, "FAIL: live time label missing LIVE indicator\n");
            return 8;
        }
    }

    // 2. PreferencesDialogF5 exposes customizable folder auto-play controls
    {
        PreferencesDialogF5 dlg;
        bool hasAuto = false, hasLoop = false, hasSort = false;
        for (auto *cb : dlg.findChildren<QCheckBox*>()) {
            if (cb->text().contains("Auto-play next video")) hasAuto = true;
            if (cb->text().contains("Loop back to first video")) hasLoop = true;
        }
        for (auto *combo : dlg.findChildren<QComboBox*>()) {
            if (combo->count() == 6 && combo->itemText(0).contains("Natural")) hasSort = true;
        }
        if (!hasAuto || !hasLoop || !hasSort) {
            std::fprintf(stderr, "FAIL: missing folder auto-play preferences widgets\n");
            return 9;
        }
    }

    // 3. M3U parser smoke test
    {
        const QString m3u =
            "#EXTM3U\n"
            "#EXTINF:-1 group-title=\"News\",Sample News\n"
            "https://example.com/news.m3u8\n"
            "#EXTINF:120 group-title=\"Docs\",Sample Doc\n"
            "https://example.com/doc.mp4\n";
        auto items = M3uParser::parse(m3u, "https://example.com/list.m3u");
        if (items.size() != 2 || items[0].title != "Sample News" || items[0].group != "News") {
            std::fprintf(stderr, "FAIL: M3uParser mismatch (got %lld items)\n", static_cast<long long>(items.size()));
            return 10;
        }
    }

    // 4. Native C++ SubtitleFetcher helpers (allowlist, title clean, local scan, Shooter hash, Store/Deflate/zip-slip)
    {
        if (!SubtitleFetcher::isAllowedUrl("https://api.subdl.com/api/v1/subtitles") ||
            !SubtitleFetcher::isAllowedUrl("https://dl.subdl.com/a.zip") ||
            !SubtitleFetcher::isAllowedUrl("https://sub.wyzie.io/search") ||
            !SubtitleFetcher::isAllowedUrl("https://sub.wyzie.ru/search") ||
            !SubtitleFetcher::isAllowedUrl("https://yts-subs.com/movie-imdb/tt0111161") ||
            SubtitleFetcher::isAllowedUrl("https://evil.example/sub.zip") ||
            SubtitleFetcher::isAllowedUrl("https://subdl.com.evil.example/a.zip") ||
            SubtitleFetcher::isAllowedUrl("file:///etc/passwd")) {
            std::fprintf(stderr, "FAIL: SubtitleFetcher::isAllowedUrl mismatch\n");
            return 12;
        }
        if (SubtitleFetcher::cleanTitle("Movie.Title.2024.1080p.BluRay.x264") != "Movie Title 2024" ||
            SubtitleFetcher::cleanTitle("Title - 2160p HDR10") != "Title") {
            std::fprintf(stderr, "FAIL: cleanTitle mismatch: %s\n",
                         SubtitleFetcher::cleanTitle("Movie.Title.2024.1080p.BluRay.x264").toUtf8().constData());
            return 13;
        }
        QString yr;
        if (SubtitleFetcher::stripYear("The Matrix 1999", &yr) != "The Matrix" || yr != "1999" ||
            SubtitleFetcher::stripYear("1917", &yr) != "1917" || !yr.isEmpty()) {
            std::fprintf(stderr, "FAIL: stripYear mismatch\n");
            return 21;
        }
        if (SubtitleFetcher::extractImdbId("Movie (tt0133093) 1080p") != "tt0133093" ||
            !SubtitleFetcher::extractImdbId("NoIdHere").isEmpty()) {
            std::fprintf(stderr, "FAIL: extractImdbId mismatch\n");
            return 22;
        }
        const QString fakeYtsHtml =
            "<div class=\"media-body\"><a href=\"/movie-imdb/tt10838180\"><h3>The Matrix Resurrections</h3></a></div>"
            "<div class=\"media-body\"><a href=\"/movie-imdb/tt0133093\"><h3>The Matrix</h3></a></div>";
        if (SubtitleFetcher::pickBestYtsMoviePath(fakeYtsHtml, "The Matrix 1999") != "/movie-imdb/tt0133093") {
            std::fprintf(stderr, "FAIL: pickBestYtsMoviePath mismatch\n");
            return 23;
        }
        if (SubtitleFetcher::detectSubtitleExtension("[Script Info]\nTitle: Test") != ".ass" ||
            SubtitleFetcher::detectSubtitleExtension("WEBVTT\n\n00:00:00.000 --> 00:00:01.000") != ".vtt" ||
            SubtitleFetcher::detectSubtitleExtension("1\n00:00:00,000 --> 00:00:01,000\nHi") != ".srt") {
            std::fprintf(stderr, "FAIL: detectSubtitleExtension mismatch\n");
            return 14;
        }

        QTemporaryDir tmpMedia;
        const QString videoPath = tmpMedia.filePath("Sample.2026.1080p.mkv");
        const QString subPath = tmpMedia.filePath("Sample.2026.1080p.eng.srt");
        QFile vf(videoPath);
        if (!vf.open(QIODevice::WriteOnly)) return 15;
        vf.write(QByteArray(16384, 'V'));
        vf.close();
        QFile sf(subPath);
        if (!sf.open(QIODevice::WriteOnly)) return 16;
        sf.write("1\n00:00:01,000 --> 00:00:03,000\nHello\n");
        sf.close();

        const auto localSubs = SubtitleFetcher::scanLocalFolder(videoPath);
        if (localSubs.size() != 1 || !localSubs[0].title.contains("eng.srt")) {
            std::fprintf(stderr, "FAIL: scanLocalFolder mismatch\n");
            return 17;
        }
        if (SubtitleFetcher::computeShooterHash(videoPath).split(';').size() != 4) {
            std::fprintf(stderr, "FAIL: computeShooterHash mismatch\n");
            return 18;
        }

        // ZIP extraction: Store, Deflate, and zip-slip rejection
        const QByteArray srtBytes = "1\n00:00:00,000 --> 00:00:02,000\nZip Store\n";
        const QByteArray assBytes = "[Script Info]\nTitle: Deflate Test\n";
        const QString outDir = tmpMedia.filePath("out");

        const QByteArray storeZip = buildTestZip({{"../../evil.srt", srtBytes}, {"good.srt", srtBytes}}, false);
        const QString storePath = SubtitleFetcher::extractFirstSubtitleFromZip(storeZip, outDir, "test");
        if (storePath.isEmpty() || !storePath.endsWith("_good.srt") || !QFile::exists(storePath)) {
            std::fprintf(stderr, "FAIL: Store ZIP / zip-slip check failed: %s\n", storePath.toUtf8().constData());
            return 19;
        }

        const QByteArray deflateZip = buildTestZip({{"nested/sample.ass", assBytes}}, true);
        const QString deflatePath = SubtitleFetcher::extractFirstSubtitleFromZip(deflateZip, outDir, "def");
        QFile df(deflatePath);
        if (deflatePath.isEmpty() || !df.open(QIODevice::ReadOnly) || df.readAll() != assBytes) {
            std::fprintf(stderr, "FAIL: Deflate ZIP extraction failed\n");
            return 20;
        }
    }

    // 5. MainWindow startup idle visibility
    {
        MainWindow mw;
        mw.show();
        QEventLoop el;
        QTimer::singleShot(350, &el, &QEventLoop::quit);
        el.exec();
        auto *idle = mw.findChild<QWidget*>("IdlePlaceholder");
        bool idleVis = idle && idle->isVisible();
        mw.close();
        if (!idleVis) {
            std::fprintf(stderr, "FAIL: IdlePlaceholder hidden on startup\n");
            return 11;
        }
    }

    std::printf("pet_player_cpp_tests: ALL PASSED\n");
    return 0;
}
