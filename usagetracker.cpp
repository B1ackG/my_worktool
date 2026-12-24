#include "usagetracker.h"

#include <QSettings>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QTime>
#include <QSet>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>
#include <algorithm>

UsageTracker::UsageTracker(QObject *parent) : QObject(parent)
{
    m_saveTimer = new QTimer(this);
    m_saveTimer->setInterval(30000);
    connect(m_saveTimer, &QTimer::timeout, this, [this]() {
        if (m_dirty)
            save();
    });
    m_saveTimer->start();
}

QString UsageTracker::key(const QDate &date)
{
    return date.toString(QStringLiteral("yyyy-MM-dd"));
}

void UsageTracker::load()
{
    m_procs.clear();
    m_hourly.clear();

    QSettings s(QStringLiteral("MyCompany"), QStringLiteral("LifeAssistant"));
    const QByteArray raw = s.value(QStringLiteral("usage_v1")).toByteArray();
    if (!raw.isEmpty()) {
        const QJsonObject root = QJsonDocument::fromJson(raw).object();
        const QJsonObject days = root.value(QStringLiteral("days")).toObject();
        for (auto it = days.begin(); it != days.end(); ++it) {
            const QString day = it.key();
            const QJsonObject obj = it.value().toObject();

            QMap<QString, int> procs;
            const QJsonObject pObj = obj.value(QStringLiteral("p")).toObject();
            for (auto pit = pObj.begin(); pit != pObj.end(); ++pit)
                procs.insert(pit.key(), pit.value().toInt());
            if (!procs.isEmpty())
                m_procs.insert(day, procs);

            QVector<int> hourly(24, 0);
            const QJsonArray hArr = obj.value(QStringLiteral("h")).toArray();
            for (int i = 0; i < hArr.size() && i < 24; ++i)
                hourly[i] = hArr.at(i).toInt();
            m_hourly.insert(day, hourly);
        }
    }
    prune();
    m_dirty = false;
}

void UsageTracker::save()
{
    prune();

    QSet<QString> dayKeys;
    for (auto it = m_procs.constBegin(); it != m_procs.constEnd(); ++it)
        dayKeys.insert(it.key());
    for (auto it = m_hourly.constBegin(); it != m_hourly.constEnd(); ++it)
        dayKeys.insert(it.key());

    QJsonObject days;
    for (const QString &day : dayKeys) {
        QJsonObject obj;
        QJsonObject pObj;
        const QMap<QString, int> procs = m_procs.value(day);
        for (auto it = procs.constBegin(); it != procs.constEnd(); ++it)
            pObj.insert(it.key(), it.value());
        obj.insert(QStringLiteral("p"), pObj);

        QJsonArray hArr;
        const QVector<int> hourly = m_hourly.value(day);
        for (int i = 0; i < 24; ++i)
            hArr.append(hourly.value(i, 0));
        obj.insert(QStringLiteral("h"), hArr);
        days.insert(day, obj);
    }

    QJsonObject root;
    root.insert(QStringLiteral("days"), days);

    QSettings s(QStringLiteral("MyCompany"), QStringLiteral("LifeAssistant"));
    s.setValue(QStringLiteral("usage_v1"), QJsonDocument(root).toJson(QJsonDocument::Compact));
    m_dirty = false;
}

void UsageTracker::prune()
{
    // 仅保留最近 14 天（含今天共 15 个日期键）
    const QString cutoff = key(QDate::currentDate().addDays(-14));
    for (auto it = m_procs.begin(); it != m_procs.end();) {
        if (it.key() < cutoff)
            it = m_procs.erase(it);
        else
            ++it;
    }
    for (auto it = m_hourly.begin(); it != m_hourly.end();) {
        if (it.key() < cutoff)
            it = m_hourly.erase(it);
        else
            ++it;
    }
}

void UsageTracker::addSecond(const QString &proc, const QDate &date)
{
    if (proc.isEmpty())
        return;
    const QString k = key(date);
    m_procs[k][proc] += 1;
    QVector<int> &hourly = m_hourly[k];
    if (hourly.size() != 24)
        hourly = QVector<int>(24, 0);
    const int hour = qBound(0, QTime::currentTime().hour(), 23);
    hourly[hour] += 1;
    m_dirty = true;
}

int UsageTracker::todayTotalSeconds() const
{
    return dayTotalSeconds(QDate::currentDate());
}

int UsageTracker::dayTotalSeconds(const QDate &date) const
{
    int sum = 0;
    const QMap<QString, int> procs = m_procs.value(key(date));
    for (auto it = procs.constBegin(); it != procs.constEnd(); ++it)
        sum += it.value();
    return sum;
}

int UsageTracker::procSeconds(const QDate &date, const QString &proc) const
{
    return m_procs.value(key(date)).value(proc, 0);
}

QList<QPair<QString, int>> UsageTracker::allApps(const QDate &date) const
{
    QList<QPair<QString, int>> out;
    const QMap<QString, int> procs = m_procs.value(key(date));
    for (auto it = procs.constBegin(); it != procs.constEnd(); ++it)
        out.append(qMakePair(it.key(), it.value()));
    std::sort(out.begin(), out.end(), [](const QPair<QString, int> &a, const QPair<QString, int> &b) {
        return a.second > b.second;
    });
    return out;
}

QList<QPair<QString, int>> UsageTracker::topApps(const QDate &date, int limit) const
{
    QList<QPair<QString, int>> all = allApps(date);
    if (limit > 0 && all.size() > limit)
        all = all.mid(0, limit);
    return all;
}

QVector<int> UsageTracker::hourlySeconds(const QDate &date) const
{
    QVector<int> hourly = m_hourly.value(key(date));
    if (hourly.size() != 24)
        hourly = QVector<int>(24, 0);
    return hourly;
}

QList<QPair<QDate, int>> UsageTracker::lastDays(int days) const
{
    QList<QPair<QDate, int>> out;
    const QDate today = QDate::currentDate();
    for (int i = days - 1; i >= 0; --i) {
        const QDate d = today.addDays(-i);
        out.append(qMakePair(d, dayTotalSeconds(d)));
    }
    return out;
}

void UsageTracker::clearToday()
{
    const QString k = key(QDate::currentDate());
    m_procs.remove(k);
    m_hourly.remove(k);
    m_dirty = true;
    save();
}

void UsageTracker::clearAll()
{
    m_procs.clear();
    m_hourly.clear();
    m_dirty = true;
    save();
}

QString UsageTracker::prettyDuration(int seconds)
{
    if (seconds <= 0)
        return QStringLiteral("0分");
    const int h = seconds / 3600;
    const int m = (seconds % 3600) / 60;
    const int s = seconds % 60;
    if (h > 0)
        return QStringLiteral("%1小时%2分").arg(h).arg(m);
    if (m > 0)
        return QStringLiteral("%1分").arg(m);
    return QStringLiteral("%1秒").arg(s);
}

// ===================== UsageBarChart =====================

static QString formatBarValue(double minutes)
{
    if (minutes < 0.05)
        return QString();
    if (minutes >= 60.0)
        return QString::number(minutes / 60.0, 'f', 1) + QStringLiteral("h");
    if (minutes >= 10.0)
        return QString::number(qRound(minutes));
    return QString::number(minutes, 'f', 1);
}

UsageBarChart::UsageBarChart(QWidget *parent) : QWidget(parent)
{
    setMinimumHeight(180);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void UsageBarChart::setTitle(const QString &title)
{
    m_title = title;
    update();
}

void UsageBarChart::setData(const QStringList &labels, const QVector<double> &values, int highlightIndex)
{
    m_labels = labels;
    m_values = values;
    m_highlight = highlightIndex;
    update();
}

void UsageBarChart::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF bg = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath bgPath;
    bgPath.addRoundedRect(bg, 10, 10);
    p.fillPath(bgPath, QColor("#ffffff"));
    p.setPen(QPen(QColor("#e4e4e9"), 1));
    p.drawPath(bgPath);

    // 标题
    QFont titleFont = font();
    titleFont.setPointSize(10);
    titleFont.setBold(true);
    p.setFont(titleFont);
    p.setPen(QColor("#1d1d1f"));
    p.drawText(QRectF(14, 8, width() - 28, 22), Qt::AlignLeft | Qt::AlignVCenter, m_title);

    const int n = m_values.size();
    if (n <= 0) {
        p.setPen(QColor("#8e8e93"));
        p.setFont(font());
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("暂无数据"));
        return;
    }

    double maxV = 0.0;
    for (int i = 0; i < n; ++i)
        maxV = qMax(maxV, m_values.at(i));
    if (maxV <= 0.0) {
        p.setPen(QColor("#8e8e93"));
        p.setFont(font());
        p.drawText(QRectF(0, 28, width(), height() - 28), Qt::AlignCenter, QStringLiteral("暂无使用记录"));
        return;
    }

    const QRectF plot(14, 38, width() - 28, height() - 38 - 24);
    if (plot.width() <= 4 || plot.height() <= 4)
        return;

    // 基线
    p.setPen(QPen(QColor("#e5e5ea"), 1));
    p.drawLine(QPointF(plot.left(), plot.bottom()), QPointF(plot.right(), plot.bottom()));

    const double slot = plot.width() / n;
    const double barW = qBound(4.0, slot * 0.6, 34.0);

    QFont valFont = font();
    valFont.setPointSize(7);
    QFont lblFont = font();
    lblFont.setPointSize(n > 12 ? 7 : 8);

    for (int i = 0; i < n; ++i) {
        const double v = m_values.at(i);
        const double cx = plot.left() + slot * (i + 0.5);

        if (v > 0.0) {
            const double h = qMax(2.0, (v / maxV) * plot.height());
            const QRectF bar(cx - barW / 2, plot.bottom() - h, barW, h);

            QLinearGradient g(bar.topLeft(), bar.bottomLeft());
            if (i == m_highlight) {
                g.setColorAt(0, QColor("#4da3ff"));
                g.setColorAt(1, QColor("#007aff"));
            } else {
                g.setColorAt(0, QColor("#9cc7ff"));
                g.setColorAt(1, QColor("#5ea6ff"));
            }

            QPainterPath bp;
            const double r = qMin(3.0, barW / 2);
            bp.moveTo(bar.left(), bar.bottom());
            bp.lineTo(bar.left(), bar.top() + r);
            bp.quadTo(bar.left(), bar.top(), bar.left() + r, bar.top());
            bp.lineTo(bar.right() - r, bar.top());
            bp.quadTo(bar.right(), bar.top(), bar.right(), bar.top() + r);
            bp.lineTo(bar.right(), bar.bottom());
            bp.closeSubpath();
            p.fillPath(bp, g);

            const QString valText = formatBarValue(v);
            if (!valText.isEmpty()) {
                p.setFont(valFont);
                p.setPen(i == m_highlight ? QColor("#007aff") : QColor("#3a3a3c"));
                p.drawText(QRectF(cx - slot / 2, bar.top() - 14, slot, 13),
                           Qt::AlignHCenter | Qt::AlignBottom, valText);
            }
        }

        const QString lbl = m_labels.value(i);
        if (!lbl.isEmpty() && !(n > 16 && (i % 2 != 0))) {
            p.setFont(lblFont);
            p.setPen(QColor("#8e8e93"));
            p.drawText(QRectF(cx - slot / 2, plot.bottom() + 4, slot, 16),
                       Qt::AlignHCenter | Qt::AlignTop, lbl);
        }
    }
}
