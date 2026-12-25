#include "TitleBar.h"
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QContextMenuEvent>
#include <QPainter>
#include <QWindow>

TitleBar::TitleBar(QWidget *parent) : QFrame(parent) {
    setObjectName("TitleBar");
    setFixedHeight(30);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(10, 0, 0, 0);
    layout->setSpacing(4);

    // 1. Title Label
    m_lblTitle = new QLabel("Pet Player", this);
    m_lblTitle->setObjectName("TitleText");
    m_lblTitle->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    layout->addWidget(m_lblTitle, 1);

    // 3. Pin Button
    m_btnPin = new PinButton(this);
    connect(m_btnPin, &QPushButton::clicked, [this]() {
        m_isPinned = !m_isPinned;
        m_btnPin->setPinned(m_isPinned);
        emit pinToggled(m_isPinned);
    });
    layout->addWidget(m_btnPin);

    // 4. Minimize
    m_btnMin = new QPushButton("－", this);
    m_btnMin->setObjectName("TitleBtn");
    m_btnMin->setFixedSize(32, 28);
    connect(m_btnMin, &QPushButton::clicked, this, &TitleBar::minimizeRequested);
    layout->addWidget(m_btnMin);

    // 5. Maximize
    m_btnMax = new QPushButton("□", this);
    m_btnMax->setObjectName("TitleBtn");
    m_btnMax->setFixedSize(32, 28);
    connect(m_btnMax, &QPushButton::clicked, this, &TitleBar::maximizeRequested);
    layout->addWidget(m_btnMax);

    // 6. Close
    m_btnClose = new QPushButton("✕", this);
    m_btnClose->setObjectName("TitleBtnClose");
    m_btnClose->setFixedSize(32, 28);
    connect(m_btnClose, &QPushButton::clicked, this, &TitleBar::closeRequested);
    layout->addWidget(m_btnClose);

    const auto buttons = findChildren<QAbstractButton*>();
    for (auto *btn : buttons) {
        btn->setFocusPolicy(Qt::NoFocus);
    }
}

void TitleBar::setTitle(const QString &title) {
    if (title.isEmpty() || title == "Pet Player") {
        m_lblTitle->setText("Pet Player");
    } else {
        m_lblTitle->setText(QString("%1 - Pet Player").arg(title));
    }
}

void TitleBar::setPinned(bool pinned) {
    m_isPinned = pinned;
    if (m_btnPin) {
        m_btnPin->setPinned(pinned);
    }
}

void TitleBar::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        if (QWidget *w = window()) {
            QPoint winPt = w->mapFromGlobal(event->globalPosition().toPoint());
            int b = 8;
            if (winPt.x() < b || winPt.x() > w->width() - b ||
                winPt.y() < b || winPt.y() > w->height() - b) {
                event->ignore();
                return;
            }
        }
        m_pressPos = event->globalPosition().toPoint();
        m_isDragging = false;
        if (QWidget *w = window()) {
            m_dragPos = event->globalPosition().toPoint() - w->pos();
        }
        event->accept();
    } else {
        event->ignore();
    }
}

void TitleBar::mouseMoveEvent(QMouseEvent *event) {
    if ((event->buttons() & Qt::LeftButton) && !m_pressPos.isNull()) {
        if ((event->globalPosition().toPoint() - m_pressPos).manhattanLength() > 5) {
            m_isDragging = true;
            if (QWidget *w = window()) {
                if (!w->isMaximized()) {
                    w->move(event->globalPosition().toPoint() - m_dragPos);
                }
            }
        }
        event->accept();
    }
}

void TitleBar::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        m_isDragging = false;
        m_pressPos = QPoint();
        event->accept();
    } else if (event->button() == Qt::MiddleButton) {
        emit middleClicked();
        event->accept();
    } else if (event->button() == Qt::RightButton) {
        emit menuRequested(event->globalPosition().toPoint());
        event->accept();
    } else {
        event->ignore();
    }
}

void TitleBar::mouseDoubleClickEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) {
        m_isDragging = false;
        emit maximizeRequested();
        event->accept();
    }
}

void TitleBar::contextMenuEvent(QContextMenuEvent *event) {
    emit menuRequested(event->globalPos());
    event->accept();
}

