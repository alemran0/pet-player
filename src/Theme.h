#pragma once

#include <QString>

namespace PetPlayerTheme {

inline const char *BG_WINDOW = "#1e1e1e";
inline const char *BG_TITLEBAR = "#292929";
inline const char *BG_CONTROLBAR = "#232323";
inline const char *BG_PANEL = "#252525";
inline const char *BORDER_MAIN = "#333333";
inline const char *BORDER_LIGHT = "#444444";
inline const char *ACCENT_BLUE = "#0080ff";
inline const char *ACCENT_BLUE_HOVER = "#1e90ff";
inline const char *ACCENT_YELLOW = "#e5a00d";
inline const char *ACCENT_RED = "#ff4500";
inline const char *TEXT_PRIMARY = "#e0e0e0";
inline const char *TEXT_SECONDARY = "#8c8c8c";
inline const char *OSD_GREEN = "#00ff00";

inline QString formatTime(double seconds) {
    if (seconds < 0) seconds = 0;
    int s = static_cast<int>(seconds);
    int hrs = s / 3600;
    int mins = (s % 3600) / 60;
    int secs = s % 60;
    if (hrs > 0) {
        return QString("%1:%2:%3")
            .arg(hrs, 2, 10, QChar('0'))
            .arg(mins, 2, 10, QChar('0'))
            .arg(secs, 2, 10, QChar('0'));
    }
    return QString("%1:%2")
        .arg(mins, 2, 10, QChar('0'))
        .arg(secs, 2, 10, QChar('0'));
}

inline const char *STYLESHEET = R"(
QWidget {
    background-color: #1e1e1e;
    color: #e0e0e0;
    font-family: "Noto Sans", -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, "Helvetica Neue", Arial, sans-serif;
    font-size: 12px;
    outline: none;
}

QFrame#TitleBar {
    background-color: #292929;
    border-bottom: 1px solid #333333;
}

QLabel#TitleText {
    color: #e0e0e0;
    font-weight: 500;
    font-size: 12px;
}

QPushButton#TitleBtn, QPushButton#TitleBtnClose {
    background-color: transparent;
    border: none;
    color: #e0e0e0;
    font-size: 14px;
    font-weight: bold;
    min-width: 32px;
    max-width: 32px;
    min-height: 28px;
    max-height: 28px;
}

QPushButton#TitleBtn:hover {
    background-color: #3c3c3c;
}

QPushButton#TitleBtnClose:hover {
    background-color: #e81123;
    color: #ffffff;
}

QFrame#ControlBar {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #282828, stop:1 #1e1e1e);
    border-top: 1px solid #333333;
}

QPushButton#ControlBtn {
    background-color: transparent;
    border: 1px solid transparent;
    border-radius: 2px;
    color: #e0e0e0;
    padding: 0px;
    min-width: 28px;
    max-width: 28px;
    min-height: 26px;
    max-height: 26px;
}

QPushButton#ControlBtn:hover {
    background-color: #3c3c3c;
    border: 1px solid #444444;
}

QPushButton#ControlBtn:pressed {
    background-color: #181818;
}

QPushButton#ControlBtn:focus {
    border: 1px solid #0080ff;
}

QPushButton#ControlBtnCheckable {
    background-color: transparent;
    border: 1px solid transparent;
    border-radius: 2px;
    color: #b0b0b0;
    font-size: 11px;
    font-weight: bold;
    min-width: 32px;
    min-height: 24px;
    max-height: 24px;
    padding: 0 4px;
}

QPushButton#ControlBtnCheckable:hover {
    background-color: #383838;
    border: 1px solid #444444;
    color: #ffffff;
}

QPushButton#ControlBtnCheckable:checked {
    background-color: #0066cc;
    border: 1px solid #0080ff;
    color: #ffffff;
}

QPushButton#ControlBtnCheckable:focus {
    border: 1px solid #0080ff;
}

QPushButton#BadgeBtn {
    background-color: #2b2b2b;
    border: 1px solid #444444;
    border-radius: 2px;
    color: #b0b0b0;
    font-size: 10px;
    font-weight: bold;
    padding: 1px 5px;
    min-width: 28px;
    max-height: 18px;
}

QPushButton#BadgeBtn:hover {
    background-color: #383838;
    border-color: #0080ff;
    color: #ffffff;
}

QPushButton#BadgeBtn:checked {
    background-color: #0066cc;
    border-color: #0080ff;
    color: #ffffff;
}

QLabel#BadgeLabel {
    background-color: #252525;
    border: 1px solid #3d3d3d;
    border-radius: 2px;
    color: #a0a0a0;
    font-size: 10px;
    font-weight: bold;
    padding: 1px 5px;
    max-height: 18px;
}

QLabel#TimeLabel {
    color: #e0e0e0;
    font-size: 11px;
    padding: 0 2px;
}

QLabel#TimeLabel:hover {
    color: #1e90ff;
}

QSlider#VolumeSlider::groove:horizontal {
    height: 4px;
    background: #3a3a3a;
    border-radius: 2px;
}

QSlider#VolumeSlider::sub-page:horizontal {
    background: #0080ff;
    border-radius: 2px;
}

QSlider#VolumeSlider::handle:horizontal {
    background: #ffffff;
    border: 1px solid #777777;
    width: 10px;
    margin: -3px 0;
    border-radius: 5px;
}

QSlider#VolumeSlider::handle:horizontal:hover {
    background: #1e90ff;
}

QMenu {
    background-color: #252525;
    border: 1px solid #333333;
    padding: 4px;
}

QMenu::item {
    background-color: transparent;
    padding: 5px 24px 5px 20px;
    color: #e0e0e0;
}

QMenu::item:selected {
    background-color: #0080ff;
    color: #ffffff;
}

QMenu::separator {
    height: 1px;
    background: #333333;
    margin: 4px 6px;
}

QTabWidget::pane {
    border: 1px solid #333333;
    background-color: #252525;
}

QTabBar::tab {
    background: #202020;
    border: 1px solid #333333;
    border-bottom: none;
    color: #8c8c8c;
    padding: 6px 14px;
    margin-right: 2px;
}

QTabBar::tab:selected {
    background: #252525;
    color: #ffffff;
    border-top: 2px solid #0080ff;
}

QPushButton {
    background-color: #2d2d2d;
    border: 1px solid #333333;
    border-radius: 2px;
    color: #e0e0e0;
    padding: 4px 12px;
    min-height: 20px;
}

QPushButton:hover {
    background-color: #3c3c3c;
    border-color: #444444;
    color: #ffffff;
}

QLineEdit, QListWidget, QTableWidget {
    background-color: #1a1a1a;
    border: 1px solid #333333;
    color: #e0e0e0;
}
)";

} // namespace PetPlayerTheme

