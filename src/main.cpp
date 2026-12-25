#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTimer>
#include <clocale>
#include "MainWindow.h"
#include "MpvController.h"

int main(int argc, char *argv[]) {
    // Ensure C locale for libmpv
    std::setlocale(LC_NUMERIC, "C");

    // Allow --help / --version to work cleanly in headless terminals without a display server
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        for (int i = 1; i < argc; ++i) {
            const QByteArray arg(argv[i]);
            if (arg == "-h" || arg == "--help" || arg == "-v" || arg == "--version") {
                qputenv("QT_QPA_PLATFORM", "offscreen");
                break;
            }
        }
    }

    // Auto-configure xcb on Wayland sessions for libmpv X11 embedding (wid) if not explicitly overridden
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM") && !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")) {
        qputenv("QT_QPA_PLATFORM", "xcb");
    }

    QApplication app(argc, argv);
    app.setApplicationName("Pet Player");
    app.setOrganizationName("PetPlayerLinux");
    app.setApplicationVersion("1.0.0");
    app.setDesktopFileName("io.github.alemran0.PetPlayer");

    // One-time migration from legacy pre-rename settings/playlists if Pet Player config doesn't exist yet
    {
        const QString configRoot = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
        const QString oldConf = configRoot + "/PotPlayerLinux/PotPlayer.conf";
        const QString newDir = configRoot + "/PetPlayerLinux";
        const QString newConf = newDir + "/PetPlayer.conf";
        if (!QFile::exists(newConf) && QFile::exists(oldConf)) {
            QDir().mkpath(newDir);
            QFile::copy(oldConf, newConf);
        }
    }

    // Re-enforce C numeric locale after Qt initialization
    std::setlocale(LC_NUMERIC, "C");

    QCommandLineParser parser;
    parser.setApplicationDescription("Pet Player for Linux (Native C++20 mpv Edition)");
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument("file", "Video file or URL to play on startup", "[file]");

    QCommandLineOption fsOption("fullscreen", "Start player directly in fullscreen mode");
    parser.addOption(fsOption);

    QCommandLineOption seekOption(QStringList() << "s" << "seek" << "start", "Seek to seconds on start", "seconds");
    parser.addOption(seekOption);

    QCommandLineOption subFileOption(QStringList() << "sub-file" << "sub" << "subtitle", "Subtitle file to load on start", "path");
    parser.addOption(subFileOption);

    QCommandLineOption userAgentOption("user-agent", "Custom User-Agent header", "ua");
    parser.addOption(userAgentOption);

    QCommandLineOption referrerOption(QStringList() << "referrer" << "referer", "HTTP Referrer header", "ref");
    parser.addOption(referrerOption);

    QCommandLineOption httpHeaderOption("http-header-fields", "HTTP Header fields", "headers");
    parser.addOption(httpHeaderOption);

    QCommandLineOption streamMenuOption("stream-menu", "Auto-open stream selector menu on startup");
    parser.addOption(streamMenuOption);

    QCommandLineOption subDialogOption("sub-dialog", "Auto-open subtitle search dialog on startup");
    parser.addOption(subDialogOption);

    QCommandLineOption recordOption("record-dialog", "Auto-open video recording dialog on startup");
    parser.addOption(recordOption);

    // Parse options non-fatally so extra mpv options from frontends like moviebox-tui don't exit
    parser.parse(app.arguments());

    if (parser.isSet("help")) {
        parser.showHelp();
        return 0;
    }
    if (parser.isSet("version")) {
        parser.showVersion();
        return 0;
    }

    const QStringList args = parser.positionalArguments();
    QString initialFile = args.isEmpty() ? QString() : args.last();

    MainWindow window(initialFile);
    window.show();

    if (parser.isSet(userAgentOption)) {
        window.getMpv()->setPropertyString("user-agent", parser.value(userAgentOption));
    }

    if (parser.isSet(referrerOption)) {
        window.getMpv()->setPropertyString("referrer", parser.value(referrerOption));
    }

    if (parser.isSet(httpHeaderOption)) {
        window.getMpv()->setPropertyString("http-header-fields", parser.value(httpHeaderOption));
    }

    if (parser.isSet(subFileOption)) {
        QString subPath = parser.value(subFileOption);
        QTimer::singleShot(300, &window, [&window, subPath]() {
            window.getMpv()->loadExternalSub(subPath);
        });
    }

    if (parser.isSet(fsOption)) {
        window.toggleFullscreen();
    }

    if (parser.isSet(seekOption)) {
        double s = parser.value(seekOption).toDouble();
        window.getMpv()->setPendingSeek(s);
    }

    if (parser.isSet(streamMenuOption)) {
        QTimer::singleShot(2800, &window, [&window]() {
            window.showStreamSelectorMenu();
        });
    }

    if (parser.isSet(subDialogOption)) {
        QTimer::singleShot(1500, &window, [&window]() {
            window.openOnlineSubtitlesDialog();
        });
    }

    if (parser.isSet(recordOption)) {
        QTimer::singleShot(500, &window, [&window]() {
            window.openVideoRecordDialog();
        });
    }

    return app.exec();
}

