#include <QCoreApplication>
#include <QKeySequence>
#include <QMap>
#include <QFile>
#include <QRegularExpression>
#include <iostream>

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    QFile file("src/MainWindow.cpp");
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        std::cerr << "Failed to open MainWindow.cpp" << std::endl;
        return 1;
    }

    QString content = QString::fromUtf8(file.readAll());
    QStringList lines = content.split('\n');

    QMap<QString, QList<QPair<int, QString>>> normMap;

    for (int lineNum = 0; lineNum < lines.size(); ++lineNum) {
        const QString &line = lines[lineNum];
        QRegularExpression re(R"(bind\(QKeySequence\(([^)]+)\))");
        auto match = re.match(line);
        if (match.hasMatch()) {
            QString arg = match.captured(1).trimmed();
            QKeySequence ks;
            if (arg.startsWith('"') && arg.endsWith('"')) {
                QString str = arg.mid(1, arg.length() - 2);
                ks = QKeySequence(str);
            } else if (arg == "Qt::Key_Space") {
                ks = QKeySequence(Qt::Key_Space);
            } else if (arg == "Qt::Key_Return") {
                ks = QKeySequence(Qt::Key_Return);
            } else if (arg == "Qt::Key_Enter") {
                ks = QKeySequence(Qt::Key_Enter);
            } else if (arg == "Qt::Key_Escape") {
                ks = QKeySequence(Qt::Key_Escape);
            } else if (arg == "Qt::Key_Tab") {
                ks = QKeySequence(Qt::Key_Tab);
            } else if (arg == "Qt::Key_Left") {
                ks = QKeySequence(Qt::Key_Left);
            } else if (arg == "Qt::Key_Right") {
                ks = QKeySequence(Qt::Key_Right);
            } else if (arg == "Qt::Key_Up") {
                ks = QKeySequence(Qt::Key_Up);
            } else if (arg == "Qt::Key_Down") {
                ks = QKeySequence(Qt::Key_Down);
            } else if (arg == "Qt::Key_Backspace") {
                ks = QKeySequence(Qt::Key_Backspace);
            } else if (arg == "Qt::Key_Insert") {
                ks = QKeySequence(Qt::Key_Insert);
            } else if (arg == "Qt::Key_Home") {
                ks = QKeySequence(Qt::Key_Home);
            } else if (arg == "Qt::Key_End") {
                ks = QKeySequence(Qt::Key_End);
            } else if (arg == "Qt::Key_PageUp") {
                ks = QKeySequence(Qt::Key_PageUp);
            } else if (arg == "Qt::Key_PageDown") {
                ks = QKeySequence(Qt::Key_PageDown);
            } else if (arg.startsWith("Qt::Key_F")) {
                int fNum = arg.mid(9).toInt();
                ks = QKeySequence(Qt::Key_F1 + (fNum - 1));
            } else {
                ks = QKeySequence(arg);
            }

            QString norm = ks.toString(QKeySequence::PortableText);
            if (norm.isEmpty()) {
                norm = QString("EMPTY_%1").arg(arg);
            }
            normMap[norm].append({lineNum + 1, arg});
        }
    }

    std::cout << "--- DUPLICATE REPORT ---" << std::endl;
    for (auto it = normMap.begin(); it != normMap.end(); ++it) {
        if (it.value().size() > 1) {
            std::cout << "Duplicate normalized shortcut: [" << it.key().toStdString() << "]" << std::endl;
            for (const auto &p : it.value()) {
                std::cout << "  Line " << p.first << ": " << p.second.toStdString() << std::endl;
            }
        }
    }
    return 0;
}

