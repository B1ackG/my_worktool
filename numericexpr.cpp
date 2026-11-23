#include "numericexpr.h"

#include <QAbstractSpinBox>
#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFocusEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QSpinBox>
#include <QtGlobal>

#include <cmath>
#include <limits>

namespace NumericExpr {
namespace {

class Parser
{
public:
    explicit Parser(const QString &text)
        : s(text)
    {
    }

    bool run(double *out)
    {
        skip();
        const double v = parseExpr();
        skip();
        if (!ok || i != s.size() || !std::isfinite(v)) {
            return false;
        }
        *out = v;
        return true;
    }

private:
    QString s;
    int i = 0;
    bool ok = true;

    void skip()
    {
        while (i < s.size() && s.at(i).isSpace()) {
            ++i;
        }
    }

    QChar peek()
    {
        skip();
        return i < s.size() ? s.at(i) : QChar();
    }

    bool eat(QChar c)
    {
        if (peek() == c) {
            ++i;
            return true;
        }
        return false;
    }

    double parseExpr()
    {
        double v = parseTerm();
        while (ok) {
            if (eat(QLatin1Char('+'))) {
                v += parseTerm();
            } else if (eat(QLatin1Char('-'))) {
                v -= parseTerm();
            } else {
                break;
            }
        }
        return v;
    }

    double parseTerm()
    {
        double v = parseFactor();
        while (ok) {
            if (eat(QLatin1Char('*'))) {
                v *= parseFactor();
            } else if (eat(QLatin1Char('/'))) {
                const double r = parseFactor();
                if (!ok) {
                    break;
                }
                if (r == 0.0) {
                    ok = false;
                    return v;
                }
                v /= r;
            } else if (eat(QLatin1Char('%'))) {
                const double r = parseFactor();
                if (!ok) {
                    break;
                }
                if (r == 0.0) {
                    ok = false;
                    return v;
                }
                v = std::fmod(v, r);
            } else {
                break;
            }
        }
        return v;
    }

    double parseFactor()
    {
        skip();
        if (eat(QLatin1Char('+'))) {
            return parseFactor();
        }
        if (eat(QLatin1Char('-'))) {
            return -parseFactor();
        }
        if (eat(QLatin1Char('('))) {
            const double v = parseExpr();
            if (!eat(QLatin1Char(')'))) {
                ok = false;
            }
            return v;
        }
        return parseNumber();
    }

    double parseNumber()
    {
        skip();
        const int start = i;
        while (i < s.size() && s.at(i).isDigit()) {
            ++i;
        }
        if (i < s.size() && s.at(i) == QLatin1Char('.')) {
            ++i;
            while (i < s.size() && s.at(i).isDigit()) {
                ++i;
            }
        }
        if (start == i || (i == start + 1 && s.at(start) == QLatin1Char('.'))) {
            ok = false;
            return 0.0;
        }
        bool conv = false;
        const double v = s.mid(start, i - start).toDouble(&conv);
        if (!conv || !std::isfinite(v)) {
            ok = false;
            return 0.0;
        }
        return v;
    }
};

class AppFilter : public QObject
{
public:
    static AppFilter *instance()
    {
        static AppFilter filter;
        return &filter;
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (!event) {
            return false;
        }
        const QEvent::Type type = event->type();
        if (type != QEvent::FocusIn && type != QEvent::FocusOut
            && type != QEvent::KeyPress && type != QEvent::ShortcutOverride) {
            return false;
        }

        auto *edit = qobject_cast<QLineEdit *>(watched);
        auto *spin = qobject_cast<QAbstractSpinBox *>(watched);
        if (edit && !isEligible(edit)) {
            edit = nullptr;
        }

        if (type == QEvent::ShortcutOverride) {
            const auto *ke = static_cast<const QKeyEvent *>(event);
            if (isExprChar(ke) && (spin || (edit && parentSpin(edit)))) {
                event->accept();
            }
            return false;
        }

        if (type == QEvent::FocusIn) {
            if (edit) {
                prepareSpinBoxEditor(edit);
            }
            return false;
        }

        if (type == QEvent::KeyPress) {
            const auto *ke = static_cast<const QKeyEvent *>(event);
            QLineEdit *target = edit;
            if (!target && spin) {
                target = spin->findChild<QLineEdit *>();
            }
            if (target && parentSpin(target)) {
                prepareSpinBoxEditor(target);
                if (isExprChar(ke)) {
                    // QAbstractSpinBox 默认把 +/- 当成步进，这里改成真正写入表达式字符。
                    target->insert(ke->text());
                    return true;
                }
            }
            if (edit && (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)) {
                apply(edit);
            }
            return false;
        }

        if (!edit) {
            return false;
        }
        const auto *fe = static_cast<const QFocusEvent *>(event);
        if (fe->reason() == Qt::PopupFocusReason) {
            return false;
        }
        apply(edit);
        return false;
    }

private:
    bool applying = false;

    static bool isExprChar(const QKeyEvent *ke)
    {
        if (!ke || ke->text().isEmpty()) {
            return false;
        }
        const QChar c = ke->text().at(0);
        return c == QLatin1Char('+') || c == QLatin1Char('-')
            || c == QLatin1Char('*') || c == QLatin1Char('/')
            || c == QLatin1Char('%') || c == QLatin1Char('(')
            || c == QLatin1Char(')');
    }

    static bool isEligible(const QLineEdit *edit)
    {
        if (!edit || edit->isReadOnly() || !edit->isEnabled()) {
            return false;
        }
        if (edit->echoMode() != QLineEdit::Normal) {
            return false;
        }
        if (!edit->inputMask().isEmpty()) {
            return false;
        }
        return true;
    }

    static QAbstractSpinBox *parentSpin(QLineEdit *edit)
    {
        for (QWidget *w = edit->parentWidget(); w; w = w->parentWidget()) {
            if (auto *spin = qobject_cast<QAbstractSpinBox *>(w)) {
                return spin;
            }
        }
        return nullptr;
    }

    static QString strippedEditText(QLineEdit *edit)
    {
        QString text = edit->text();
        if (auto *spin = qobject_cast<QSpinBox *>(parentSpin(edit))) {
            const QString prefix = spin->prefix();
            const QString suffix = spin->suffix();
            if (!prefix.isEmpty() && text.startsWith(prefix)) {
                text = text.mid(prefix.size());
            }
            if (!suffix.isEmpty() && text.endsWith(suffix)) {
                text.chop(suffix.size());
            }
        } else if (auto *spin = qobject_cast<QDoubleSpinBox *>(parentSpin(edit))) {
            const QString prefix = spin->prefix();
            const QString suffix = spin->suffix();
            if (!prefix.isEmpty() && text.startsWith(prefix)) {
                text = text.mid(prefix.size());
            }
            if (!suffix.isEmpty() && text.endsWith(suffix)) {
                text.chop(suffix.size());
            }
        }
        return text.trimmed();
    }

    static void prepareSpinBoxEditor(QLineEdit *edit)
    {
        QAbstractSpinBox *spin = parentSpin(edit);
        if (!spin) {
            return;
        }
        spin->setKeyboardTracking(false);
        if (edit->validator()) {
            edit->setValidator(nullptr);
        }
    }

    void apply(QLineEdit *edit)
    {
        if (applying || !edit) {
            return;
        }
        const QString raw = strippedEditText(edit);
        double value = 0.0;
        if (!looksLike(raw) || !evaluate(raw, &value)) {
            return;
        }

        applying = true;
        if (auto *spin = qobject_cast<QSpinBox *>(parentSpin(edit))) {
            const int iv = qBound(spin->minimum(),
                                  qRound(value),
                                  spin->maximum());
            spin->setValue(iv);
        } else if (auto *spin = qobject_cast<QDoubleSpinBox *>(parentSpin(edit))) {
            spin->setValue(qBound(spin->minimum(), value, spin->maximum()));
        } else {
            const QString result = format(value);
            if (edit->text() != result) {
                edit->setText(result);
            }
        }
        applying = false;
    }
};

} // namespace

bool looksLike(const QString &text)
{
    const QString s = text.trimmed();
    if (s.size() < 2) {
        return false;
    }

    bool hasDigit = false;
    bool hasBinaryOp = false;
    QChar prev;
    bool prevSet = false;
    for (int idx = 0; idx < s.size(); ++idx) {
        const QChar c = s.at(idx);
        if (c.isSpace()) {
            continue;
        }
        if (c.isDigit() || c == QLatin1Char('.')) {
            hasDigit = hasDigit || c.isDigit();
            prev = c;
            prevSet = true;
            continue;
        }
        if (c == QLatin1Char('(') || c == QLatin1Char(')')) {
            hasBinaryOp = true;
            prev = c;
            prevSet = true;
            continue;
        }
        if (c == QLatin1Char('+') || c == QLatin1Char('-')
            || c == QLatin1Char('*') || c == QLatin1Char('/')
            || c == QLatin1Char('%')) {
            const bool unary = (!prevSet || prev == QLatin1Char('(')
                                || prev == QLatin1Char('+') || prev == QLatin1Char('-')
                                || prev == QLatin1Char('*') || prev == QLatin1Char('/')
                                || prev == QLatin1Char('%'))
                               && (c == QLatin1Char('+') || c == QLatin1Char('-'));
            if (!unary) {
                hasBinaryOp = true;
            }
            prev = c;
            prevSet = true;
            continue;
        }
        return false;
    }
    return hasDigit && hasBinaryOp;
}

bool evaluate(const QString &text, double *out)
{
    if (!out) {
        return false;
    }
    Parser parser(text);
    return parser.run(out);
}

QString format(double value)
{
    if (!std::isfinite(value)) {
        return QString();
    }
    const double rounded = std::round(value);
    if (std::fabs(value - rounded) < 1e-9
        && std::fabs(value) < static_cast<double>(std::numeric_limits<qint64>::max())) {
        return QString::number(static_cast<qint64>(rounded));
    }
    return QString::number(value, 'g', 12);
}

QString evaluateIfExpr(const QString &text)
{
    if (!looksLike(text)) {
        return text;
    }
    double value = 0.0;
    if (!evaluate(text, &value)) {
        return text;
    }
    return format(value);
}

void Filter::install(QCoreApplication *app)
{
    if (!app) {
        return;
    }
    app->installEventFilter(AppFilter::instance());
}

} // namespace NumericExpr
