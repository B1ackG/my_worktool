#include "appstyle.h"

#include <QApplication>
#include <QFont>
#include <QPalette>
#include <QPointer>
#include <QVector>
#include <QWidget>

#include <algorithm>

namespace {

// 视觉基准（对齐 macOS Sonoma / iOS 17 浅色）
constexpr const char *kAccent      = "#007aff";
constexpr const char *kAccentHover = "#1a88ff";
constexpr const char *kAccentPress = "#0064d2";
constexpr const char *kText        = "#1d1d1f";

// 设计基准字号（磅）
constexpr qreal kBasePointSize = 10.0;

qreal g_scale = 1.0;

// 把样式表里所有 "Npx" 按当前缩放换算，圆角、内边距、字号、图标尺寸一起变。
QString scalePixels(const QString &css, qreal scale)
{
    if (qFuzzyCompare(scale, 1.0))
        return css;

    QString out;
    out.reserve(css.size() + css.size() / 8);
    int i = 0;
    while (i < css.size()) {
        const int px = css.indexOf(QStringLiteral("px"), i);
        if (px < 0) {
            out += css.mid(i);
            break;
        }
        int numStart = px;
        while (numStart > i
               && (css.at(numStart - 1).isDigit() || css.at(numStart - 1) == QLatin1Char('.'))) {
            --numStart;
        }
        if (numStart == px) { // 不是数字（例如 url 里的 px），原样保留
            out += css.mid(i, px - i + 2);
            i = px + 2;
            continue;
        }
        out += css.mid(i, numStart - i);
        bool ok = false;
        const qreal value = css.mid(numStart, px - numStart).toDouble(&ok);
        if (ok) {
            const int scaledValue = value <= 0.0 ? 0 : qMax(1, qRound(value * scale));
            out += QString::number(scaledValue);
        } else {
            out += css.mid(numStart, px - numStart);
        }
        out += QStringLiteral("px");
        i = px + 2;
    }
    return out;
}

// tint/primary/danger 会把内联样式写到控件上，缩放变化后需要重新生成。
enum class StyleKind { Tint, Primary, Danger };

struct StyledEntry {
    QPointer<QWidget> widget;
    StyleKind kind = StyleKind::Tint;
    AppStyle::Tone tone = AppStyle::Blue;
    bool bold = true;
};

QVector<StyledEntry> g_entries;

struct ToneColors {
    const char *bg;
    const char *hover;
    const char *border;
    const char *text;
};

ToneColors toneColors(AppStyle::Tone tone)
{
    switch (tone) {
    case AppStyle::Green:
        return {"#e8f8ee", "#ddf4e6", "#cdeed9", "#1b7f3b"};
    case AppStyle::Orange:
        return {"#fff4e5", "#ffeed9", "#ffe1c2", "#b25e00"};
    case AppStyle::Red:
        return {"#ffeceb", "#ffe3e1", "#ffd3d0", "#c4271c"};
    case AppStyle::Purple:
        return {"#f4edfd", "#efe4fb", "#e5d5f7", "#7a3fb0"};
    case AppStyle::Gray:
        return {"#f2f2f6", "#ebeaf0", "#e2e2e8", "#3a3a3c"};
    case AppStyle::Blue:
    default:
        return {"#e9f1ff", "#dfeaff", "#d2e3ff", "#0062cc"};
    }
}

const char *toneTextColor(AppStyle::Tone tone)
{
    switch (tone) {
    case AppStyle::Green:  return "#248a3d";
    case AppStyle::Orange: return "#c26a00";
    case AppStyle::Red:    return "#e03128";
    case AppStyle::Purple: return "#8944ab";
    case AppStyle::Gray:   return "#6e6e73";
    case AppStyle::Blue:
    default:               return kAccent;
    }
}

} // namespace

namespace AppStyle {

QColor textColor(Tone tone)
{
    return QColor(QString::fromLatin1(toneTextColor(tone)));
}

QColor accent()
{
    return QColor(QString::fromLatin1(kAccent));
}

QString baseStyleSheet()
{
    return QStringLiteral(R"QSS(
/* ---------- 基础 ---------- */
QWidget {
    color: #1d1d1f;
    font-size: 13px;
}
QMainWindow, QDialog {
    background: #f5f5f7;
}
QStackedWidget, QScrollArea, QScrollArea > QWidget > QWidget {
    background: transparent;
    border: none;
}
QLabel {
    background: transparent;
}
QLabel:disabled {
    color: #b0b0b5;
}

/* ---------- 菜单栏 / 菜单 ---------- */
QMenuBar {
    background: #ffffff;
    border: none;
    border-bottom: 1px solid #ececf0;
    padding: 3px 6px;
    spacing: 2px;
}
QMenuBar::item {
    background: transparent;
    padding: 5px 10px;
    border-radius: 6px;
}
QMenuBar::item:selected {
    background: #eeeef2;
}
QMenuBar::item:pressed {
    background: #e4e4ea;
}
QMenu {
    background: #ffffff;
    border: 1px solid #e4e4e9;
    border-radius: 10px;
    padding: 6px;
}
QMenu::item {
    padding: 6px 26px 6px 14px;
    border-radius: 6px;
    color: #1d1d1f;
}
QMenu::item:selected {
    background: #007aff;
    color: #ffffff;
}
QMenu::item:disabled {
    color: #b0b0b5;
}
QMenu::separator {
    height: 1px;
    background: #ececf0;
    margin: 6px 10px;
}
QMenu::indicator {
    width: 14px;
    height: 14px;
    margin-left: 6px;
}

/* ---------- 按钮 ---------- */
QPushButton {
    background: #ffffff;
    border: 1px solid #d8d8de;
    border-radius: 8px;
    padding: 5px 14px;
    min-height: 21px;
    color: #1d1d1f;
}
QPushButton:hover {
    background: #f7f7fa;
    border-color: #cbcbd3;
}
QPushButton:pressed {
    background: #ececf1;
    border-color: #c2c2cb;
}
QPushButton:default {
    background: #007aff;
    border: 1px solid #007aff;
    color: #ffffff;
    font-weight: 600;
}
QPushButton:default:hover {
    background: #1a88ff;
    border-color: #1a88ff;
}
QPushButton:disabled {
    background: #fafafa;
    border-color: #e6e6eb;
    color: #b0b0b5;
}
QPushButton[variant="primary"] {
    background: #007aff;
    border: 1px solid #007aff;
    color: #ffffff;
    font-weight: 600;
}
QPushButton[variant="primary"]:hover {
    background: #1a88ff;
    border-color: #1a88ff;
}
QPushButton[variant="primary"]:pressed {
    background: #0064d2;
    border-color: #0064d2;
}
QPushButton[variant="primary"]:disabled {
    background: #b9d9ff;
    border-color: #b9d9ff;
    color: #ffffff;
}
QPushButton[variant="danger"] {
    background: #ffffff;
    border: 1px solid #ffd0cc;
    color: #e03128;
    font-weight: 600;
}
QPushButton[variant="danger"]:hover {
    background: #fff1f0;
    border-color: #ffbdb8;
}
QPushButton[variant="danger"]:pressed {
    background: #ffe5e3;
}

/* ---------- 输入控件 ---------- */
QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox, QDateEdit, QTimeEdit {
    background: #ffffff;
    border: 1px solid #d8d8de;
    border-radius: 8px;
    padding: 4px 8px;
    min-height: 21px;
    selection-background-color: #007aff;
    selection-color: #ffffff;
}
QLineEdit:hover, QComboBox:hover, QSpinBox:hover, QDoubleSpinBox:hover {
    border-color: #c4c4cc;
}
QLineEdit:focus, QComboBox:focus, QSpinBox:focus, QDoubleSpinBox:focus,
QDateEdit:focus, QTimeEdit:focus {
    border-color: #007aff;
}
QLineEdit:disabled, QComboBox:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled {
    background: #f4f4f7;
    color: #a8a8ae;
    border-color: #e6e6eb;
}
QComboBox {
    padding-right: 24px;
}
QComboBox::drop-down {
    subcontrol-origin: padding;
    subcontrol-position: center right;
    width: 22px;
    border: none;
    background: transparent;
}
QComboBox::down-arrow {
    image: url(:/ui/chevron-down.png);
    width: 10px;
    height: 10px;
}
QComboBox::down-arrow:disabled {
    image: none;
}
QComboBox QAbstractItemView {
    background: #ffffff;
    border: 1px solid #e4e4e9;
    border-radius: 8px;
    padding: 4px;
    outline: 0;
    selection-background-color: #007aff;
    selection-color: #ffffff;
}
QComboBox QAbstractItemView::item {
    padding: 5px 8px;
    border-radius: 6px;
    min-height: 20px;
}
QSpinBox, QDoubleSpinBox {
    padding-right: 17px;
}
QSpinBox::up-button, QDoubleSpinBox::up-button {
    subcontrol-origin: padding;
    subcontrol-position: top right;
    width: 15px;
    height: 10px;
    border: none;
    background: transparent;
}
QSpinBox::down-button, QDoubleSpinBox::down-button {
    subcontrol-origin: padding;
    subcontrol-position: bottom right;
    width: 15px;
    height: 10px;
    border: none;
    background: transparent;
}
QSpinBox::up-button:hover, QDoubleSpinBox::up-button:hover,
QSpinBox::down-button:hover, QDoubleSpinBox::down-button:hover {
    background: #eef0f4;
}
QSpinBox::up-arrow, QDoubleSpinBox::up-arrow {
    image: url(:/ui/chevron-up.png);
    width: 8px;
    height: 8px;
}
QSpinBox::down-arrow, QDoubleSpinBox::down-arrow {
    image: url(:/ui/chevron-down.png);
    width: 8px;
    height: 8px;
}
QSpinBox::up-arrow:disabled, QDoubleSpinBox::up-arrow:disabled,
QSpinBox::down-arrow:disabled, QDoubleSpinBox::down-arrow:disabled {
    image: none;
}
QSpinBox::up-button:disabled, QDoubleSpinBox::up-button:disabled,
QSpinBox::down-button:disabled, QDoubleSpinBox::down-button:disabled {
    background: transparent;
}
QTextEdit, QPlainTextEdit {
    background: #ffffff;
    border: 1px solid #e2e2e7;
    border-radius: 10px;
    padding: 6px;
    selection-background-color: #007aff;
    selection-color: #ffffff;
}
QTextEdit:focus, QPlainTextEdit:focus {
    border-color: #c9c9d1;
}

/* ---------- 复选 / 单选 ---------- */
QCheckBox, QRadioButton {
    spacing: 7px;
}
QCheckBox:disabled, QRadioButton:disabled {
    color: #b0b0b5;
}
QCheckBox::indicator {
    width: 15px;
    height: 15px;
    border: 1px solid #c7c7cc;
    border-radius: 4px;
    background: #ffffff;
}
QCheckBox::indicator:hover {
    border-color: #9a9aa2;
}
QCheckBox::indicator:checked {
    background: #007aff;
    border-color: #007aff;
    image: url(:/ui/check-white.png);
}
QCheckBox::indicator:checked:hover {
    background: #1a88ff;
    border-color: #1a88ff;
}
QCheckBox::indicator:indeterminate {
    background: #007aff;
    border-color: #007aff;
}
QCheckBox::indicator:disabled {
    background: #f5f5f8;
    border-color: #e4e4e9;
}
QCheckBox::indicator:checked:disabled {
    background: #b9d9ff;
    border-color: #b9d9ff;
}
QRadioButton::indicator {
    width: 15px;
    height: 15px;
    border: 1px solid #c7c7cc;
    border-radius: 8px;
    background: #ffffff;
}
QRadioButton::indicator:hover {
    border-color: #9a9aa2;
}
QRadioButton::indicator:checked {
    background: #007aff;
    border-color: #007aff;
}
QRadioButton::indicator:disabled {
    background: #f5f5f8;
    border-color: #e4e4e9;
}

/* ---------- 分组卡片 ---------- */
QGroupBox {
    background: #ffffff;
    border: 1px solid #e8e8ed;
    border-radius: 12px;
    margin-top: 18px;
    padding: 15px 14px 12px 14px;
    font-weight: 600;
}
QGroupBox::title {
    subcontrol-origin: margin;
    subcontrol-position: top left;
    left: 6px;
    top: 1px;
    padding: 0 4px;
    color: #6e6e73;
    background: transparent;
    font-size: 12px;
    font-weight: 600;
}

/* ---------- 表格 / 列表 ---------- */
QTableView, QTableWidget, QTreeView, QListView {
    background: #ffffff;
    alternate-background-color: #fafafc;
    border: 1px solid #e6e6eb;
    border-radius: 10px;
    gridline-color: #eeeef2;
    selection-background-color: #007aff;
    selection-color: #ffffff;
    outline: 0;
}
QTableView::item, QTableWidget::item {
    border: none;
    padding: 3px 6px;
}
QTableView::item:selected, QTableWidget::item:selected {
    background: #007aff;
    color: #ffffff;
}
QHeaderView {
    background: transparent;
    border: none;
}
QHeaderView::section {
    background: #f7f7fa;
    color: #6e6e73;
    padding: 7px 8px;
    border: none;
    border-right: 1px solid #eeeef2;
    border-bottom: 1px solid #e6e6eb;
    font-weight: 600;
}
QHeaderView::section:last {
    border-right: none;
}
QTableCornerButton::section {
    background: #f7f7fa;
    border: none;
    border-bottom: 1px solid #e6e6eb;
}

/* ---------- 标签页（分段控件） ---------- */
QTabWidget::pane {
    border: none;
    background: transparent;
    margin-top: 8px;
}
QTabWidget::tab-bar {
    alignment: left;
}
QTabBar {
    background: #ededf1;
    border-radius: 9px;
    qproperty-drawBase: 0;
}
QTabBar::tab {
    background: transparent;
    color: #5c5c61;
    border: 1px solid transparent;
    border-radius: 7px;
    padding: 3px 11px;
    margin: 2px;
    min-height: 18px;
}
QTabBar::tab:hover:!selected {
    background: #e3e3e9;
}
QTabBar::tab:selected {
    background: #ffffff;
    color: #1d1d1f;
    border: 1px solid #dcdce2;
    font-weight: 600;
}
QTabBar::tab:disabled {
    color: #b0b0b5;
}
QTabBar::scroller {
    width: 18px;
}

/* ---------- 滚动条 ---------- */
QScrollBar:vertical {
    background: transparent;
    width: 11px;
    margin: 2px 2px 2px 3px;
}
QScrollBar::handle:vertical {
    background: #c9c9cf;
    border-radius: 4px;
    min-height: 32px;
}
QScrollBar::handle:vertical:hover {
    background: #adadb4;
}
QScrollBar:horizontal {
    background: transparent;
    height: 11px;
    margin: 3px 2px 2px 2px;
}
QScrollBar::handle:horizontal {
    background: #c9c9cf;
    border-radius: 4px;
    min-width: 32px;
}
QScrollBar::handle:horizontal:hover {
    background: #adadb4;
}
QScrollBar::add-line, QScrollBar::sub-line {
    width: 0;
    height: 0;
    background: transparent;
    border: none;
}
QScrollBar::add-page, QScrollBar::sub-page {
    background: transparent;
}
QAbstractScrollArea::corner {
    background: transparent;
    border: none;
}

/* ---------- 分割条 ---------- */
QSplitter::handle {
    background: transparent;
}
QSplitter::handle:horizontal {
    width: 8px;
}
QSplitter::handle:vertical {
    height: 8px;
}
QSplitter::handle:hover {
    background: #dcdce2;
    border-radius: 4px;
}

/* ---------- 状态栏 / 工具提示 ---------- */
QStatusBar {
    background: #ffffff;
    border-top: 1px solid #ececf0;
    color: #6e6e73;
}
QStatusBar::item {
    border: none;
}
QToolTip {
    background: #ffffff;
    color: #1d1d1f;
    border: 1px solid #e0e0e6;
    border-radius: 8px;
    padding: 5px 9px;
}

/* ---------- 进度条 ---------- */
QProgressBar {
    background: #ededf1;
    border: none;
    border-radius: 4px;
    height: 8px;
    text-align: center;
    color: #6e6e73;
}
QProgressBar::chunk {
    background: #007aff;
    border-radius: 4px;
}
)QSS");
}

QString styleSheet()
{
    return scalePixels(baseStyleSheet(), g_scale);
}

qreal uiScale()
{
    return g_scale;
}

int scaled(int px)
{
    return px <= 0 ? 0 : qMax(1, qRound(px * g_scale));
}

void install(QApplication &app)
{
    g_scale = 1.0;
    QFont font(QStringLiteral("Noto Sans CJK SC"));
    font.setFamilies({QStringLiteral("SF Pro Text"),
                      QStringLiteral("PingFang SC"),
                      QStringLiteral("Noto Sans CJK SC"),
                      QStringLiteral("Microsoft YaHei UI"),
                      QStringLiteral("Segoe UI"),
                      QStringLiteral("Helvetica Neue"),
                      QStringLiteral("sans-serif")});
    font.setPointSizeF(kBasePointSize * g_scale);
    font.setStyleStrategy(QFont::PreferAntialias);
    app.setFont(font);

    QPalette pal = app.palette();
    pal.setColor(QPalette::Window, QColor(QStringLiteral("#f5f5f7")));
    pal.setColor(QPalette::WindowText, QColor(QString::fromLatin1(kText)));
    pal.setColor(QPalette::Base, QColor(QStringLiteral("#ffffff")));
    pal.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#fafafc")));
    pal.setColor(QPalette::Text, QColor(QString::fromLatin1(kText)));
    pal.setColor(QPalette::Button, QColor(QStringLiteral("#ffffff")));
    pal.setColor(QPalette::ButtonText, QColor(QString::fromLatin1(kText)));
    pal.setColor(QPalette::BrightText, QColor(QStringLiteral("#ffffff")));
    pal.setColor(QPalette::Highlight, accent());
    pal.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
    pal.setColor(QPalette::ToolTipBase, QColor(QStringLiteral("#ffffff")));
    pal.setColor(QPalette::ToolTipText, QColor(QString::fromLatin1(kText)));
    pal.setColor(QPalette::PlaceholderText, QColor(QStringLiteral("#a1a1a6")));
    pal.setColor(QPalette::Disabled, QPalette::Text, QColor(QStringLiteral("#b0b0b5")));
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(QStringLiteral("#b0b0b5")));
    pal.setColor(QPalette::Disabled, QPalette::WindowText, QColor(QStringLiteral("#b0b0b5")));
    app.setPalette(pal);

    app.setStyleSheet(styleSheet());
}

namespace {

void rememberStyled(QWidget *w, StyleKind kind, AppStyle::Tone tone, bool bold)
{
    for (StyledEntry &entry : g_entries) {
        if (entry.widget == w) {
            entry.kind = kind;
            entry.tone = tone;
            entry.bold = bold;
            return;
        }
    }
    StyledEntry entry;
    entry.widget = w;
    entry.kind = kind;
    entry.tone = tone;
    entry.bold = bold;
    g_entries.append(entry);

    if (g_entries.size() % 64 == 0) {
        g_entries.erase(std::remove_if(g_entries.begin(), g_entries.end(),
                                       [](const StyledEntry &e) { return e.widget.isNull(); }),
                        g_entries.end());
    }
}

void applyTintStyle(QWidget *w, Tone tone, bool bold)
{
    const ToneColors c = toneColors(tone);
    w->setStyleSheet(QStringLiteral(
                         "QPushButton {"
                         "  background: %1;"
                         "  border: %6px solid %2;"
                         "  color: %3;"
                         "  border-radius: %7px;"
                         "  padding: %8px %9px;"
                         "  min-height: %10px;"
                         "  font-weight: %4;"
                         "}"
                         "QPushButton:hover { background: %5; }"
                         "QPushButton:pressed { background: %2; }"
                         "QPushButton:disabled { background: #f6f6f9; border-color: #ececf1; color: #b6b6bc; }")
                         .arg(QString::fromLatin1(c.bg),
                              QString::fromLatin1(c.border),
                              QString::fromLatin1(c.text),
                              bold ? QStringLiteral("600") : QStringLiteral("400"),
                              QString::fromLatin1(c.hover))
                         .arg(scaled(1))
                         .arg(scaled(8))
                         .arg(scaled(5))
                         .arg(scaled(14))
                         .arg(scaled(21)));
}

void applyPrimaryStyle(QWidget *w)
{
    w->setStyleSheet(QStringLiteral(
                         "QPushButton {"
                         "  background: %1;"
                         "  border: %4px solid %1;"
                         "  color: #ffffff;"
                         "  border-radius: %5px;"
                         "  padding: %6px %7px;"
                         "  min-height: %8px;"
                         "  font-weight: 600;"
                         "}"
                         "QPushButton:hover { background: %2; border-color: %2; }"
                         "QPushButton:pressed { background: %3; border-color: %3; }"
                         "QPushButton:disabled { background: #b9d9ff; border-color: #b9d9ff; color: #ffffff; }")
                         .arg(QString::fromLatin1(kAccent),
                              QString::fromLatin1(kAccentHover),
                              QString::fromLatin1(kAccentPress))
                         .arg(scaled(1))
                         .arg(scaled(8))
                         .arg(scaled(5))
                         .arg(scaled(14))
                         .arg(scaled(21)));
}

void applyDangerStyle(QWidget *w)
{
    w->setStyleSheet(QStringLiteral(
        "QPushButton {"
        "  background: #ffffff;"
        "  border: %1px solid #ffd0cc;"
        "  color: #e03128;"
        "  border-radius: %2px;"
        "  padding: %3px %4px;"
        "  min-height: %5px;"
        "  font-weight: 600;"
        "}"
        "QPushButton:hover { background: #fff1f0; border-color: #ffbdb8; }"
        "QPushButton:pressed { background: #ffe5e3; }"
        "QPushButton:disabled { color: #f0a9a4; border-color: #ffe3e0; background: #fffafa; }")
        .arg(scaled(1))
        .arg(scaled(8))
        .arg(scaled(5))
        .arg(scaled(14))
        .arg(scaled(21)));
}

void reapplyStyledWidgets()
{
    for (const StyledEntry &entry : qAsConst(g_entries)) {
        if (!entry.widget)
            continue;
        switch (entry.kind) {
        case StyleKind::Tint:
            applyTintStyle(entry.widget, entry.tone, entry.bold);
            break;
        case StyleKind::Primary:
            applyPrimaryStyle(entry.widget);
            break;
        case StyleKind::Danger:
            applyDangerStyle(entry.widget);
            break;
        }
    }
}

} // namespace

void setUiScale(qreal scale)
{
    scale = qBound(AppStyle::kMinUiScale, scale, AppStyle::kMaxUiScale);
    // 5% 一档：拖动窗口时不必每一帧都重刷整棵控件树
    scale = qRound(scale * 20.0) / 20.0;
    if (qAbs(scale - g_scale) < 0.001)
        return;

    g_scale = scale;
    if (qApp) {
        QFont font = qApp->font();
        font.setPointSizeF(kBasePointSize * scale);
        qApp->setFont(font);
        qApp->setStyleSheet(styleSheet());
    }
    reapplyStyledWidgets();
}

void tint(QWidget *w, Tone tone, bool bold)
{
    if (!w)
        return;
    rememberStyled(w, StyleKind::Tint, tone, bold);
    applyTintStyle(w, tone, bold);
}

void primary(QWidget *w)
{
    if (!w)
        return;
    rememberStyled(w, StyleKind::Primary, Blue, true);
    applyPrimaryStyle(w);
}

void danger(QWidget *w)
{
    if (!w)
        return;
    rememberStyled(w, StyleKind::Danger, Red, true);
    applyDangerStyle(w);
}

void setTextTone(QWidget *w, Tone tone, bool bold)
{
    if (!w)
        return;
    w->setStyleSheet(QStringLiteral("color: %1; font-weight: %2;")
                         .arg(QString::fromLatin1(toneTextColor(tone)),
                              bold ? QStringLiteral("600") : QStringLiteral("400")));
}

} // namespace AppStyle
