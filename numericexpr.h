#ifndef NUMERICEXPR_H
#define NUMERICEXPR_H

#include <QString>

class QCoreApplication;
class QLineEdit;
class QObject;

namespace NumericExpr {

// 整段文本是否像算术表达式（例如 5+5、(1+2)*3），纯数字不算。
bool looksLike(const QString &text);
bool evaluate(const QString &text, double *out);
QString format(double value);
// 若是可计算表达式则返回结果字符串，否则返回原文。
QString evaluateIfExpr(const QString &text);

class Filter
{
public:
    static void install(QCoreApplication *app);

private:
    Filter() = default;
};

} // namespace NumericExpr

#endif
