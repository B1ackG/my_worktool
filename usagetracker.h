#ifndef USAGETRACKER_H
#define USAGETRACKER_H

#include <QObject>
#include <QMap>
#include <QVector>
#include <QDate>
#include <QStringList>
#include <QTimer>
#include <QWidget>
#include <QPair>

// 记录每天各程序前台活跃时长（秒）与分时活跃时长（24 个小时桶），
// 数据以 JSON 形式保存在 QSettings("MyCompany", "LifeAssistant") 的 usage_v1 键中。
class UsageTracker : public QObject
{
    Q_OBJECT
public:
    explicit UsageTracker(QObject *parent = nullptr);

    void addSecond(const QString &proc, const QDate &date);
    void save();
    void load();

    int todayTotalSeconds() const;
    int dayTotalSeconds(const QDate &date) const;
    int procSeconds(const QDate &date, const QString &proc) const;
    QList<QPair<QString, int>> allApps(const QDate &date) const; // 按秒数降序
    QList<QPair<QString, int>> topApps(const QDate &date, int limit) const;
    QVector<int> hourlySeconds(const QDate &date) const;         // 24 个桶
    QList<QPair<QDate, int>> lastDays(int days) const;           // 旧 -> 新

    void clearToday();
    void clearAll();

    static QString prettyDuration(int seconds); // "1小时23分" / "45分" / "30秒"

private:
    static QString key(const QDate &date);
    void prune();

    QMap<QString, QMap<QString, int>> m_procs;  // "yyyy-MM-dd" -> proc -> seconds
    QMap<QString, QVector<int>> m_hourly;       // "yyyy-MM-dd" -> 24 个小时桶
    QTimer *m_saveTimer = nullptr;
    bool m_dirty = false;
};

// 简易柱状图控件：用于展示近 7 天每日使用与今日分时使用
class UsageBarChart : public QWidget
{
    Q_OBJECT
public:
    explicit UsageBarChart(QWidget *parent = nullptr);

    void setTitle(const QString &title);
    // values 单位为分钟；highlightIndex 高亮某个柱（如今天/当前小时）
    void setData(const QStringList &labels, const QVector<double> &values, int highlightIndex = -1);

    QSize sizeHint() const override { return QSize(460, 210); }
    QSize minimumSizeHint() const override { return QSize(300, 170); }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_title;
    QStringList m_labels;
    QVector<double> m_values;
    int m_highlight = -1;
};

#endif // USAGETRACKER_H
