#ifndef RESTOVERLAY_H
#define RESTOVERLAY_H

#include <QWidget>
#include <QTimer>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QString>

// 全屏休息遮罩：覆盖所有屏幕、置顶、不可用 Alt+F4 关闭。
// 两种模式：
//  - RestCountdown：疲劳休息倒计时，结束后自动隐藏并发出 restFinished()
//  - PersistentBlock：时长上限/夜间管控阻断，只能通过推迟按钮暂时关闭（由外部控制次数）
class RestOverlay : public QWidget
{
    Q_OBJECT
public:
    enum Mode { RestCountdown, PersistentBlock };
    explicit RestOverlay(QWidget *parent = nullptr);

    void startRest(const QString &icon, const QString &title, const QString &message,
                   int seconds, int postponeLeft, const QString &postponeText = QString());
    void startBlock(const QString &icon, const QString &title, const QString &message,
                    const QString &subMessage, int postponeLeft, const QString &postponeText = QString());
    void setBlockSubMessage(const QString &text);
    void stop();

    bool isActive() const { return m_active; }
    Mode mode() const { return m_mode; }

signals:
    void postponeRequested();
    void restFinished();

protected:
    void paintEvent(QPaintEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void showEvent(QShowEvent *event) override;

private slots:
    void onTick();

private:
    void applyGeometry();
    void refreshPostponeButton();
    void updateCountdownText();

    QLabel *m_iconLabel = nullptr;
    QLabel *m_titleLabel = nullptr;
    QLabel *m_msgLabel = nullptr;
    QLabel *m_subLabel = nullptr;
    QLabel *m_countdownLabel = nullptr;
    QProgressBar *m_progress = nullptr;
    QPushButton *m_postponeBtn = nullptr;
    QTimer *m_timer = nullptr;
    QTimer *m_topTimer = nullptr;

    Mode m_mode = RestCountdown;
    bool m_active = false;
    int m_total = 0;
    qint64 m_endMs = 0;
    qint64 m_remainingMs = 0;
    int m_postponeLeft = 0;
    QString m_postponeText;
};

// 右下角轻提示：不抢焦点、不打断操作，倒计时结束或点击后自动消失
class ReminderToast : public QWidget
{
    Q_OBJECT
public:
    explicit ReminderToast(QWidget *parent = nullptr);

    void showMessage(const QString &icon, const QString &title, const QString &message, int seconds);
    bool isActive() const { return m_active; }

signals:
    void finished();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private slots:
    void onTick();

private:
    void reposition();
    void finish();

    QTimer *m_timer = nullptr;
    QString m_icon;
    QString m_title;
    QString m_message;
    int m_total = 1;
    int m_remaining = 1;
    bool m_active = false;
};

#endif // RESTOVERLAY_H
