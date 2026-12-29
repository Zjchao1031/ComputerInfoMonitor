#include "ui/theme.h"

#include <QColor>
#include <QLatin1String>
#include <QStringLiteral>

namespace monitor::theme
{

QString styleSheet()
{
    QString result = QStringLiteral(R"(
QWidget {
    color: @textPrimary;
}
QStackedWidget#pageStack,
QWidget#page {
    background-color: transparent;
}
QWidget#statusHeader {
    background-color: transparent;
}
QLabel#pageTitle {
    color: @accentYellow;
    font-size: 24px;
    font-weight: 700;
}
QToolButton#monitorCard {
    background-color: rgba(12, 28, 48, 0.46);
    border: 1px solid rgba(88, 217, 255, 0.20);
    border-radius: 8px;
    padding: 0;
}
QToolButton#monitorCard:enabled:hover,
QToolButton#monitorCard:enabled:focus {
    border-color: @accentCyan;
}
QToolButton#monitorCard:pressed {
    background-color: rgba(88, 217, 255, 0.15);
    border-color: @accentYellow;
}
QToolButton#monitorCard QLabel:disabled {
    color: @textSecondary;
}
QLabel#cardArrow {
    font-size: 17px;
    font-weight: 700;
    color: @accentCyan;
}
QLabel#cardTitle {
    color: @accentCyan;
    font-size: 16px;
    font-weight: 700;
}
QLabel#hardwareName {
    color: @textPrimary;
    font-size: 15px;
    font-weight: 600;
}
QFrame#cardSeparator {
    background-color: rgba(88, 217, 255, 0.24);
    border: none;
    min-height: 1px;
    max-height: 1px;
}
QLabel#metricLabel {
    color: @textSecondary;
    font-size: 13px;
}
QLabel#metricValue {
    color: @textPrimary;
    font-size: 18px;
    font-weight: 600;
}
QLabel#metricUnit {
    color: @textSecondary;
    font-size: 12px;
    font-weight: 500;
}
QToolButton#monitorCard QLabel#cardTitle {
    font-size: 18px;
}
QToolButton#monitorCard QLabel#hardwareName {
    font-size: 17px;
}
QToolButton#monitorCard QLabel#metricLabel {
    font-size: 16px;
}
QToolButton#monitorCard QLabel#metricValue {
    font-size: 24px;
    font-weight: 700;
}
QToolButton#monitorCard QLabel#metricUnit {
    font-size: 14px;
    font-weight: 600;
}
QLabel#memoryValue {
    color: @textPrimary;
    font-size: 26px;
    font-weight: 700;
}
QFrame#powerStrip {
    background-color: transparent;
    border: none;
}
QLabel#powerTitle {
    color: @textSecondary;
    font-size: 15px;
    font-weight: 600;
}
QLabel#powerValue {
    color: @textPrimary;
    font-size: 27px;
    font-weight: 700;
}
QLabel#powerUnit {
    color: @textSecondary;
    font-size: 15px;
    font-weight: 600;
}
QWidget#connectionStatus {
    background-color: rgba(12, 20, 36, 0.94);
    border-radius: 5px;
}
QLabel#connectionText {
    color: @textPrimary;
    font-size: 15px;
    font-weight: 600;
}
QLabel#connectionText[connectionTone="warning"] {
    color: @delayed;
}
QLabel#connectionText[connectionTone="critical"] {
    color: @offline;
}
QLabel#connectionDot {
    border-radius: 6px;
}
QLabel#connectionDot[connectionTone="starting"] {
    background-color: @accentCyan;
}
QLabel#connectionDot[connectionTone="online"] {
    background-color: @online;
}
QLabel#connectionDot[connectionTone="warning"] {
    background-color: @delayed;
}
QLabel#connectionDot[connectionTone="critical"] {
    background-color: @offline;
}
QLabel#connectionDot[connectionTone="unavailable"] {
    background-color: @textSecondary;
}
QLabel#lastUpdated {
    color: @textSecondary;
    font-size: 13px;
}
QToolButton#backButton {
    background-color: transparent;
    border: none;
    color: @accentYellow;
    font-size: 14px;
    font-weight: 600;
    padding: 0;
}
QToolButton#backButton:hover,
QToolButton#backButton:focus,
QToolButton#backButton:pressed {
    color: @accentCyan;
}
QLabel#detailTitle {
    color: @textPrimary;
    font-size: 20px;
    font-weight: 700;
}
QListView#sensorTree QScrollBar:vertical {
    width: 5px;
    margin: 0;
    background: rgba(88, 217, 255, 0.12);
}
QListView#sensorTree QScrollBar::handle:vertical {
    background: rgba(88, 217, 255, 0.65);
    min-height: 18px;
    border-radius: 2px;
}
QListView#sensorTree QScrollBar::add-line:vertical,
QListView#sensorTree QScrollBar::sub-line:vertical {
    height: 0;
}
QListView#sensorTree QScrollBar::add-page:vertical,
QListView#sensorTree QScrollBar::sub-page:vertical {
    background: transparent;
}
QWidget#memoryDetail QLabel#metricLabel {
    color: @textPrimary;
    font-size: 18px;
}
QWidget#memoryDetail QLabel#memoryValue {
    color: @accentYellow;
    font-size: 26px;
    font-weight: 700;
}
)");

    result.replace(QLatin1String("@textPrimary"), QLatin1String(kTextPrimary));
    result.replace(QLatin1String("@textSecondary"), QLatin1String(kTextSecondary));
    result.replace(QLatin1String("@accentYellow"), QLatin1String(kAccentYellow));
    result.replace(QLatin1String("@accentCyan"), QLatin1String(kAccentCyan));
    result.replace(QLatin1String("@online"), QLatin1String(kOnline));
    result.replace(QLatin1String("@delayed"), QLatin1String(kDelayed));
    result.replace(QLatin1String("@offline"), QLatin1String(kOffline));
    return result;
}

QString connectionStateText(ConnectionState state)
{
    switch (state)
    {
    case ConnectionState::Starting:
        return QStringLiteral("正在连接");
    case ConnectionState::Online:
        return QStringLiteral("在线");
    case ConnectionState::Delayed:
        return QStringLiteral("数据延迟");
    case ConnectionState::Offline:
        return QStringLiteral("PC 离线");
    case ConnectionState::NetworkUnavailable:
        return QStringLiteral("网络未连接");
    case ConnectionState::ServiceUnavailable:
        return QStringLiteral("LHM 不可用");
    case ConnectionState::ParseError:
        return QStringLiteral("数据格式错误");
    }

    return QStringLiteral("状态未知");
}

} // namespace monitor::theme

