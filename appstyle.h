#ifndef APPSTYLE_H
#define APPSTYLE_H

#include <QColor>
#include <QString>
#include <QtGlobal>

class QApplication;
class QLabel;
class QWidget;

// 全局视觉主题：以 macOS / iOS 的浅色设计语言为基准。
// 所有颜色、圆角、间距集中在这里，页面代码不再写死颜色值。
namespace AppStyle {

enum Tone {
    Blue,
    Green,
    Orange,
    Red,
    Purple,
    Gray
};

// 设计基准尺寸：窗口为该尺寸时缩放为 1.0
constexpr qreal kDesignWidth = 1480.0;
constexpr qreal kDesignHeight = 920.0;

// 缩放上下限：再小人眼吃力，再大只是空白变多
constexpr qreal kMinUiScale = 0.75;
constexpr qreal kMaxUiScale = 1.25;

// 安装调色板 + 全局样式表 + 字体，需在 QApplication 构造后调用一次
void install(QApplication &app);

// 全局等比缩放：窗口尺寸变化时由 MainWindow 调用。
// 会同步调整基准字号、样式表里的所有 px 值与淡色按钮的内边距。
void setUiScale(qreal scale);
qreal uiScale();

// 把设计稿像素换算成当前缩放下的像素（最少 1px）
int scaled(int px);

// 给按钮/容器套一层「淡色胶囊」语义色（Apple 的 tinted 按钮）
void tint(QWidget *w, Tone tone, bool bold = true);

// 主操作按钮：实心强调色
void primary(QWidget *w);

// 危险操作按钮：白底红字
void danger(QWidget *w);

// 只改文字颜色（状态标签用）
void setTextTone(QWidget *w, Tone tone, bool bold = true);

QColor textColor(Tone tone);
QColor accent();
QString styleSheet();

} // namespace AppStyle

#endif // APPSTYLE_H
