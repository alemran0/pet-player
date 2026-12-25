#pragma once

#include <QWidget>
#include <QPainter>
#include <QPixmap>
#include <QIcon>
#include <QCoreApplication>
#include <QMouseEvent>
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QFileInfo>
#include <QStandardPaths>
#include <QDir>
#include <QWindow>

class IdlePlaceholder : public QWidget {
    Q_OBJECT
public:
    explicit IdlePlaceholder(QWidget *parent = nullptr) : QWidget(parent) {
        setObjectName("IdlePlaceholder");
        setAcceptDrops(true);
        setMouseTracking(true);
        setAutoFillBackground(true);
        setAttribute(Qt::WA_OpaquePaintEvent, true);

        QStringList candidates = {
            "resources/icons/io.github.alemran0.PetPlayer.svg",
            "resources/icons/hicolor/256x256/apps/io.github.alemran0.PetPlayer.png",
            QCoreApplication::applicationDirPath() + "/resources/icons/hicolor/256x256/apps/io.github.alemran0.PetPlayer.png",
            QCoreApplication::applicationDirPath() + "/../share/icons/hicolor/256x256/apps/io.github.alemran0.PetPlayer.png",
            QCoreApplication::applicationDirPath() + "/../share/icons/hicolor/scalable/apps/io.github.alemran0.PetPlayer.svg",
            "/usr/share/icons/hicolor/256x256/apps/io.github.alemran0.PetPlayer.png",
            "/usr/local/share/icons/hicolor/256x256/apps/io.github.alemran0.PetPlayer.png",
            "/usr/share/pixmaps/io.github.alemran0.PetPlayer.png",
            QDir::homePath() + "/.local/share/icons/hicolor/256x256/apps/io.github.alemran0.PetPlayer.png"
        };
        for (const QString &c : candidates) {
            if (QFile::exists(c)) {
                m_logo = QPixmap(c);
                if (!m_logo.isNull()) break;
            }
        }
        if (m_logo.isNull()) {
            m_logo = QIcon::fromTheme("io.github.alemran0.PetPlayer").pixmap(128, 128);
        }
        if (m_logo.isNull()) {
            QString iconPath = QStandardPaths::locate(QStandardPaths::GenericDataLocation, "icons/hicolor/256x256/apps/io.github.alemran0.PetPlayer.png");
            if (!iconPath.isEmpty()) {
                m_logo = QPixmap(iconPath);
            }
        }
    }

signals:
    void filesDropped(const QStringList &files);
    void doubleClicked();
    void contextMenuRequested(const QPoint &globalPos);

protected:
    void paintEvent(QPaintEvent *event) override {
        Q_UNUSED(event);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);

        // Solid dark background
        p.fillRect(rect(), QColor("#1e1e1e"));

        int cx = width() / 2;
        int cy = height() / 2 - 20;

        // Pet Player icon
        int iconSize = 72;
        QRect iconRect(cx - iconSize / 2, cy - iconSize / 2 - 25, iconSize, iconSize);
        if (!m_logo.isNull()) {
            p.drawPixmap(iconRect, m_logo.scaled(iconSize, iconSize, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        } else {
            // Vector fallback: rounded badge with play arrow
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#e6a100"));
            p.drawRoundedRect(iconRect, 16, 16);
            p.setBrush(Qt::white);
            QPolygonF triangle;
            triangle << QPointF(cx - 10, cy - 25 - 18)
                     << QPointF(cx - 10, cy - 25 + 18)
                     << QPointF(cx + 16, cy - 25);
            p.drawPolygon(triangle);
        }

        // Title
        p.setPen(QColor("#e0e0e0"));
        QFont titleFont = font();
        titleFont.setPointSize(18);
        titleFont.setBold(true);
        p.setFont(titleFont);
        p.drawText(QRect(0, cy + 25, width(), 30), Qt::AlignCenter, "Pet Player");

        // Subtitle / Prompt
        p.setPen(QColor("#777777"));
        QFont subFont = font();
        subFont.setPointSize(10);
        subFont.setBold(false);
        p.setFont(subFont);
        p.drawText(QRect(0, cy + 55, width(), 25), Qt::AlignCenter, "Drop media files here, or press F3 to open");
    }

    void dragEnterEvent(QDragEnterEvent *event) override {
        if (event->mimeData()->hasUrls()) {
            event->acceptProposedAction();
        }
    }

    void dropEvent(QDropEvent *event) override {
        const auto urls = event->mimeData()->urls();
        QStringList files;
        for (const auto &u : urls) {
            if (u.isLocalFile()) files.append(u.toLocalFile());
        }
        if (!files.isEmpty()) {
            emit filesDropped(files);
            event->acceptProposedAction();
        }
    }

    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton) {
            if (QWidget *topWin = window()) {
                QPoint winPt = topWin->mapFromGlobal(event->globalPosition().toPoint());
                int b = 8;
                if (winPt.x() < b || winPt.x() > topWin->width() - b ||
                    winPt.y() < b || winPt.y() > topWin->height() - b) {
                    event->ignore();
                    return;
                }
            }
            m_isDragging = false;
            m_pressPos = event->globalPosition().toPoint();
            if (QWidget *topWin = window()) {
                m_dragStartPos = event->globalPosition().toPoint() - topWin->pos();
            }
        }
        event->accept();
    }

    void mouseMoveEvent(QMouseEvent *event) override {
        if (event->buttons() & Qt::LeftButton) {
            if ((event->globalPosition().toPoint() - m_pressPos).manhattanLength() > 4) {
                QWidget *topWin = window();
                if (topWin && !topWin->isMaximized() && !topWin->isFullScreen()) {
                    m_isDragging = true;
                    topWin->move(event->globalPosition().toPoint() - m_dragStartPos);
                }
            }
        }
        event->accept();
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton) {
            emit doubleClicked();
            event->accept();
        }
    }

    void contextMenuEvent(QContextMenuEvent *event) override {
        emit contextMenuRequested(event->globalPos());
        event->accept();
    }

private:
    QPixmap m_logo;
    QPoint m_pressPos;
    QPoint m_dragStartPos;
    bool m_isDragging = false;
};

