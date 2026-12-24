#ifndef LIFEASSISTANTWIDGET_H
#define LIFEASSISTANTWIDGET_H

#include <QWidget>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTimer>
#include <QTimeEdit>
#include <QSettings>
#include <QComboBox>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QTableWidget>
#include <QCheckBox>
#include <QCalendarWidget>
#include <QSplitter>
#include <QSpinBox>
#include <QElapsedTimer>
#include <QTabWidget>
#include <QListWidget>
#include <QStackedWidget>
#include <QProcess>
#include <QDateTime>
#include <QDate>
#include <QHash>
#include <QQueue>
#include <QStringList>
#include "capturewindow.h"
#include "ruledialog.h"
#include "usagetracker.h"
#include "restoverlay.h"

class TodoBoard;
class TodoPageWidget;

class LifeAssistantWidget : public QWidget
{
    Q_OBJECT

public:
    explicit LifeAssistantWidget(QWidget *parent = nullptr);
    ~LifeAssistantWidget();
    bool isWorkdayToday() const { return isCurrentDayWorkday; }

private slots:
    void updateFocusWindow();
    void onFocusProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onFocusProcessTimeout();
    void onSecondTick();
    void checkTasks();
    void addTask();
    void saveSettings();
    void loadSettings();
    void onHolidayDataReceived(QNetworkReply *reply);
    void updateHolidayColors();
    void startPickWindow();
    void addShieldRule();
    void editShieldRule();
    void removeShieldRule();
    void showRuleContextMenu(const QPoint &pos);
    void showTaskContextMenu(const QPoint &pos);
    void editTaskAt(int row);
    void onProcessCaptured(const QString &proc);
    void onWatchProcessCaptured(const QString &title);
    void toggleFatigue(bool enabled);
    void onSidebarChanged(int index);
    void checkWorkDay();
    void checkIdleShutdown();
    void onIdleShutdownToggled(bool enabled);

    void onRestPostpone();
    void onRestFinished();
    void onToastFinished();
    void refreshStatsUi();
    void exportStatsCsv();
    void clearTodayStats();
    void addAppLimitRow(const QString &proc = QString(), int minutes = 60, bool enabled = true);

private:
    struct AppLimit {
        QString proc;
        int minutes;
        bool enabled;
    };
    enum OverlayPurpose { OverlayNone = 0, OverlayFatigueRest, OverlayNightBlock, OverlayDailyBlock };

    QListWidget *sidebarList = nullptr;
    QStackedWidget *stackedWidget = nullptr;

    // 工作助手
    QLabel *focusInfoLabel = nullptr;
    QLabel *processNameLabel = nullptr;
    QTableWidget *taskTable = nullptr;
    QListWidget *ruleListWidget = nullptr;
    QList<ShieldRule> rules;
    QTableWidget *workTable = nullptr;
    QComboBox *provinceCombo = nullptr;
    QLineEdit *companySearchEdit = nullptr;
    QCalendarWidget *calendar = nullptr;
    QList<QDate> holidays;
    QLabel *workDayLabel = nullptr;

    // 顶部状态摘要
    QLabel *usageSummaryLabel = nullptr;

    // 疲劳提醒
    QCheckBox *fatigueCheck = nullptr;
    QSpinBox *workSpin = nullptr;
    QSpinBox *restSpin = nullptr;
    QCheckBox *restOverlayCheck = nullptr;
    QCheckBox *restLockCheck = nullptr;
    QSpinBox *restPostponeSpin = nullptr;
    QSpinBox *idleThresholdSpin = nullptr;

    // 护眼与健康提醒
    QCheckBox *eyeCheck = nullptr;
    QSpinBox *eyeIntervalSpin = nullptr;
    QSpinBox *eyeDurationSpin = nullptr;
    QCheckBox *stretchCheck = nullptr;
    QSpinBox *stretchIntervalSpin = nullptr;
    QCheckBox *waterCheck = nullptr;
    QSpinBox *waterIntervalSpin = nullptr;

    // 时长限额与夜间管控
    QCheckBox *dailyLimitCheck = nullptr;
    QSpinBox *dailyLimitSpin = nullptr;
    QCheckBox *nightCheck = nullptr;
    QTimeEdit *nightStartEdit = nullptr;
    QTimeEdit *nightEndEdit = nullptr;
    QSpinBox *limitPostponeSpin = nullptr;
    QTableWidget *appLimitTable = nullptr;

    // 使用统计页
    QTabWidget *featureTabs = nullptr;
    QWidget *statsTabPage = nullptr;
    QLabel *todayTotalLabel = nullptr;
    QLabel *todayContinuousLabel = nullptr;
    QTableWidget *appStatTable = nullptr;
    UsageBarChart *weekChart = nullptr;
    UsageBarChart *hourChart = nullptr;

    // 定时器与进程
    QTimer *focusTimer = nullptr;
    QTimer *checkTimer = nullptr;
    QTimer *focusTimeoutTimer = nullptr;
    QProcess *focusProcess = nullptr;

    QPushButton *pickBtn = nullptr;
    QCheckBox *idleEnableCheck = nullptr;
    QTimeEdit *idleStartEdit = nullptr;
    QLineEdit *idleProcEdit = nullptr;
    QSpinBox *idleDelaySpin = nullptr;
    QLabel *idleStatusLabel = nullptr;
    bool idleArmed = false;
    bool countdownActive = false;
    QDateTime countdownEndsAt;
    bool isPicking = false;

    // 使用追踪与健康状态
    UsageTracker *usageTracker = nullptr;
    RestOverlay *restOverlay = nullptr;
    ReminderToast *toast = nullptr;
    QQueue<QStringList> toastQueue; // [icon, title, message, seconds]
    int continuousSeconds = 0;
    bool lastIdleState = false;
    bool fatigueResting = false;
    int fatiguePostponeLeft = 0;
    OverlayPurpose overlayPurpose = OverlayNone;
    int eyeSeconds = 0;
    int stretchSeconds = 0;
    int waterSeconds = 0;
    int stretchTipIndex = 0;
    int statsTickCounter = 0;

    // 限额管控状态
    QDate limitDay;
    int dailyLimitPostponeLeft = 0;
    int nightPostponeLeft = 0;
    QDateTime dailyLimitSnoozeUntil;
    QDateTime nightSnoozeUntil;
    QHash<QString, QDateTime> appLimitToastAt;

    // 桌面待办便签（胶囊常驻屏幕右侧）
    TodoBoard *todoBoard = nullptr;
    TodoPageWidget *todoPage = nullptr;

    CaptureWindow *captureWin = nullptr;
    QNetworkAccessManager *networkManager = nullptr;
    bool isCurrentDayWorkday = true;

    QString lastFocusTitle;
    QString lastFocusProc;

    QString getActiveWindowTitle() const;
    QString getActiveWindowProcessName() const;
    int getIdleSeconds() const;
    int idleThresholdSeconds() const;
    void requestFocusSnapshot();
    void applyFocusSnapshot(const QString &title, const QString &proc);
    void shutdownSystem();
    void scheduleShutdown(int seconds);
    void abortShutdown();
    void setIdleArmed(bool armed);
    void updateIdleStatusLabel(const QString &text);
    bool isWatchedWindowForeground(const QString &watchedTitle) const;
    bool executeBlockAction(const QString &title, const QString &proc);
    void closeForegroundApp(const QString &proc);
    bool checkSingleRule(const ShieldRule &rule, const QString &title, const QString &proc);
    bool isBrowser(const QString &proc);
    void updateRuleListUI();
    bool isSelfProcess(const QString &proc) const;

    void startFatigueRest();
    void updateLimits();
    void updateHealthReminders();
    void enforceAppLimits(const QString &proc);
    void showToast(const QString &icon, const QString &title, const QString &message, int seconds);
    QList<AppLimit> collectAppLimits() const;
    void resetDayCountersIfNeeded();
    void lockWorkStation();
};

#endif // LIFEASSISTANTWIDGET_H
