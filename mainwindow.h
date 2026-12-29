#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QTcpSocket>
#include <QTcpServer>
#include <QTcpSocket>
#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QPainter>
#include <QPainterPath>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QTextEdit>
#include <QGroupBox>
#include <QComboBox>
#include <QCheckBox>
#include <QProgressBar>
#include <QTimer>
#include <QElapsedTimer>
#include <QScrollBar>
#include <functional>
#include <QStackedWidget>
#include <QListWidget>
#include <QSerialPort>
#include <QSerialPortInfo>
#include <QSettings>
#include <QProcess>
#include <QFileDialog>
#include <QTabWidget>
#include <QTableWidget>
#include <QHeaderView>
#include <QMenu>
#include <QAction>
#include <QSystemTrayIcon>
#include <QJsonObject>
#include <QJsonArray>
#include <QSet>
#include <QHash>
#include <QDirIterator>
#include <QPainter>
#include <QPolygonF>
#include <QFileInfo>
#include <QDateTime>
#include "modbusslave.h"

class LifeAssistantWidget;
class DeepSeekClient;
class QCloseEvent;
class QDialog;
class QEvent;
class QRadioButton;
class QShortcut;

// 轻量折线图：浅色卡片底 + 强调色曲线，风格与整体主题一致
class MonitorChart : public QWidget {
    Q_OBJECT
public:
    explicit MonitorChart(QWidget *parent = nullptr) : QWidget(parent) {
        setMinimumSize(220, 110);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }
    void addValue(double val) {
        values.append(val);
        while (values.size() > kMaxPoints)
            values.removeFirst();
        update();
    }
    void clear() { values.clear(); update(); }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF card = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath cardPath;
        cardPath.addRoundedRect(card, 10, 10);
        p.fillPath(cardPath, QColor(0xF8F8FA));
        p.setPen(QPen(QColor(0xE9E9EE), 1));
        p.drawPath(cardPath);

        const QRectF plot = card.adjusted(14, 14, -14, -14);
        p.setPen(QPen(QColor(0xECECF1), 1));
        for (int i = 1; i < 4; ++i) {
            const qreal y = plot.top() + plot.height() * i / 4.0;
            p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        }
        if (values.isEmpty())
            return;

        const int offset = kMaxPoints - values.size();
        const qreal stepX = plot.width() / qreal(kMaxPoints - 1);
        QPolygonF line;
        for (int i = 0; i < values.size(); ++i) {
            const qreal x = plot.left() + stepX * (offset + i);
            const qreal v = qBound(0.0, values.at(i), 100.0);
            const qreal y = plot.bottom() - v / 100.0 * plot.height();
            line << QPointF(x, y);
        }

        // 曲线下方渐隐填充
        QPolygonF area = line;
        area << QPointF(line.last().x(), plot.bottom())
             << QPointF(line.first().x(), plot.bottom());
        QLinearGradient grad(0, plot.top(), 0, plot.bottom());
        grad.setColorAt(0.0, QColor(0, 122, 255, 56));
        grad.setColorAt(1.0, QColor(0, 122, 255, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(grad);
        p.drawPolygon(area);

        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0x007AFF), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(line);

        p.setBrush(QColor(0x007AFF));
        p.setPen(QPen(Qt::white, 1.5));
        p.drawEllipse(line.last(), 3.5, 3.5);
    }
private:
    static constexpr int kMaxPoints = 20;
    QList<double> values;
};

struct GitWorkGoal {
    QString id;
    QString title;
    QString startDate;
    QString endDate;
    QString actualDate;
    QString parentId;
    QString branchName;
    bool started = false;
    QString remark;
    int diffLines = 0; // 本次刷新统计，不持久化
    int difficulty = 0; // 子任务星级（1 星 = 5000 行 +/− 变更），根目标为 0
};

struct GitRootProgressInfo {
    double totalPercent = 0.0;
    double timePercent = 0.0;
    double taskPercent = 0.0;
    int descendantCount = 0;
    int completedCount = 0;
    double totalWeight = 0.0;
    double completedWeight = 0.0;
    bool hasSubGoals = false;
};

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();
    void onImportStandardFileClicked();

    /** Worktree 管理对话框用：切换当前 Git 工作目录并写入记忆。 */
    void enterGitRepoPath(const QString &path);
    /** 仅写入记忆（不切换当前目录激活逻辑以外的副作用也可触发 activate）。 */
    void rememberGitRepoPath(const QString &path);
    void forgetGitRepoPath(const QString &path);
    void appendGitLogHtml(const QString &html);
    void refreshAfterWorktreeApply();

    enum class Float32WordOrder {
        CDAB = 0,
        ABCD = 1,
        BADC = 2,
        DCBA = 3
    };
    enum class Float64WordOrder {
        GHEF_CDAB = 0,
        ABCD_EFGH = 1,
        BADC_FEHG = 2,
        DCBA_HGFE = 3
    };

protected:
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private slots:
    // Pages Navigation
    void onNavSelectionChanged(QListWidgetItem *current, QListWidgetItem *previous);

    // Modbus Slots
    void onConnectClicked();
    void onDisconnectClicked();
    void onReadCoilsClicked();
    void onReadInputsClicked();
    void onReadHoldingRegistersClicked();
    void onReadInputRegistersClicked();
    void onWriteSingleCoilClicked();
    void onWriteSingleRegisterClicked();
    void onWriteMultipleCoilsClicked();
    void onWriteMultipleRegistersClicked();
    void onDisplayFormatChanged(int index);
    void onContinuousReadToggled(bool checked);
    void onSocketConnected();
    void onSocketDisconnected();
    void onSocketReadyRead();
    void onSocketError(QAbstractSocket::SocketError error);
    void onContinuousReadTimer();
    void saveConnectionHistory(const QString &ip);
    void loadConnectionHistory();

    // Add these helper methods
    void saveAutoScene();
    void loadAutoScene();
    void refreshWaveChannelsTable();
    void sortWaveChannels();
    void updateSimTickTimerState();
    int findWaveChannelIndex(const QString &device, quint16 addr) const;
    QString waveChannelDescription(const QString &device, quint16 addr) const;
    void toggleWaveChannelAt(int row);
    void removeWaveChannelAt(int row);
    void loadWaveChannelIntoForm(int index);
    void applyWaveChannelFromForm();
    void updateWaveFormApplyButton();
    QJsonArray waveformsToJson() const;
    void applyWaveformsFromJson(const QJsonArray &waveArr);

    // Serial Port Slots
    void onSerialOpenClicked();
    void onSerialCloseClicked();
    void onSerialSendClicked();
    void onSerialRead();
    void refreshSerialPorts();

    // Git Slots
    void onGitSelectDirClicked();
    void onGitOpenDirClicked();
    void onGitCloneClicked();
    void fillEmptyGitRepoFromClone(const QString &workDir, const QString &cloneUrl,
                                   bool shallow = true);
    void onGitRefreshBranchesClicked(bool fetchRemote = false);
    void onGitCancelNetworkClicked();
    void onGitAutoFetchToggled(bool checked);
    void onGitAutoPushAfterCommitToggled(bool checked);
    void onGitPendingStatusBarTick();
    void onGitPendingBlinkTick();
    void onGitPendingTrayMessageClicked();
    void onGitCheckoutClicked();
    void onGitApplyMainOntoFeatureClicked();
    void onGitCreateBranchClicked(); // 新增：创建新分支
    void onGitDeleteBranchClicked(); // 新增：删除分支
    void onGitAddClicked();
    void onGitCommitClicked();
    void onGitAiCommitMsgClicked();
    void onGitAskDeepSeekClicked();
    void onGitDeepSeekSettingsClicked();
    void onGitPushClicked();
    void onGitPullClicked();
    void onGitSmartSyncClicked();
    void onGitMergeClicked();
    void onGitRebaseClicked();
    void onGitStatusClicked();
    void onGitDiffClicked();
    void onGitFetchClicked();
    void onGitStashClicked();
    void onGitStashPopClicked();
    void onGitStashListClicked();
    void onGitAutoDiffReminderToggled(bool checked);
    void onHmiTestRunClicked();
    void onHmiTestStopClicked();
    void onGitAutoDiffReminderTick();
    void onGitOpenIgnoreClicked();
    void onGitGetSshKeyClicked(); // 新增：获取SSH公钥
    void onGitRemoteAddClicked(); // 链接远程：init / 首次提交 / main / origin / push
    void onGitRemoteProtocolClicked();
    void onGitQuickBranchSwitchClicked();
    void onGitCheckIgnoreClicked();
    void onGitWorktreeManageClicked();
    void onGitWorktreeRevisionClicked();
    void onGitRefreshLogClicked();
    void onGitCherryPickClicked();
    void onGitCherryPickContinueClicked();
    void onGitCherryPickAbortClicked();
    void onGitResetClicked();
    void onGitSoftResetClicked();   // <--- 新增
    void onGitCopyForDailyReportClicked();
    void onGitOpenDailyReportClicked();
    void onGitOpenSkillsClicked();
    void onWinDeployClicked();
    void onDeepSeekCommitMsgReady(const QString &content);
    void onDeepSeekCommitMsgFailed(const QString &error);
    void onDeepSeekGitHelpReady(const QString &content);
    void onDeepSeekGitHelpFailed(const QString &error);
    void onGitRemoveHistoryClicked();
    void onGitConsoleCommandSubmitted();
    void onGitDirChanged();
    void onGitBranchSelectionChanged();
    void onGitGoalAddClicked();
    void onGitGoalEditClicked();
    void onGitGoalDeleteClicked();
    void onGitGoalStartClicked();
    void onGitGoalRowDoubleClicked(int row, int column);
    void onGitGoalContextMenu(const QPoint &pos);
    void onScpTransferClicked();
    void onScpUseBackupClicked();
    void onScpRunRemoteClicked();
    void onScpOpenRunLogsClicked();
    void onRebootTargetClicked();
    void onScpTargetActivated(int index);
    void saveScpTargetHistory();
    void loadScpTargetHistory();
    void applyScpPasswordForCurrentTarget();
    void onMonitorUsageToggled();
    void onMonitorTimer();
    void runDiagnosticCommands(int pid);

    // Performance Monitor Slots
    void onPerformanceMonitorToggled(bool checked);
    void onPerformanceTimer();

    // Common
    void onClearLogClicked();

    // Settings
    void onAutostartToggled(bool checked);
    void showPlatformModeDialog();
    void showCloseBehaviorDialog();
    void onTrayActivated(QSystemTrayIcon::ActivationReason reason);
    void onTrayShowClicked();
    void onTrayQuitClicked();
    void quitApplication();

    // Simulator Slots
    void onStartSimulatorClicked();
    void onStopSimulatorClicked();
    void onSimSetRegisterClicked();
    void onSimSetBitClicked();
    void onSimWriteValuesClicked();
    void onSimRandomValuesClicked();
    void onApplyFaultSettingsClicked();
    void onExportHistoryClicked();
    void onRegisterOperation(quint16 addr, quint16 value, const QString &opType);
    void onRegistersChanged(const QVector<QPair<quint16, quint16>> &ops, const QString &opType);
    void onSimShowContextMenu(const QPoint &pos);
    void onSimSetFormat(const QString &format);
    void onSimShowWaveformEditor(int row);

private:
    enum class CloseBehavior {
        Ask = 0,
        MinimizeToTray = 1,
        Quit = 2
    };

    void createWidgets();
    void createLayouts();
    void createConnections();
    void createMenus();
    // 依据屏幕可用区域与界面最小尺寸确定初始窗口大小/位置，避免非全屏时控件被裁掉
    void applyInitialWindowGeometry();
    // 控件随窗口等比缩放：resize 后延时应用，避免拖动时反复重排
    void applyAdaptiveUiScale();
    void updateScaledMetrics(qreal scale);
    void setupSystemTray();
    void syncAutostartActionState();
    bool isAutostartEnabled() const;
    bool setAutostartEnabled(bool enabled);
    QString autostartDesktopFilePath() const;
    QString autostartShortcutFilePath() const;
    QString autostartRegistryKey() const;
    void refreshAutostartEntryIfNeeded();
    CloseBehavior closeBehavior() const;
    void setCloseBehavior(CloseBehavior behavior);
    bool promptCloseBehavior(CloseBehavior *chosenOut);
    void onCommitDataRequest(class QSessionManager &manager);
    bool isSessionEnding() const;
    void beginSessionShutdown();
    void minimizeToTray();
    void restoreFromTray();
    
    // Helpers to init pages
    QWidget* createModbusPage();
    QWidget* createSerialPage();
    QWidget* createGitPage();
    QWidget* createSimulatorPage();
    QWidget* createHmiTestPage();
    QWidget* createTcpAssistantPage();
    QWidget* createPerformancePage();
    QWidget* createLifeAssistantPage();

    // --- Main UI Structure ---
    QAction *actAutostart = nullptr;
    QAction *actExeReminder = nullptr;
    QAction *actDeepSeekSettings = nullptr;
    QSystemTrayIcon *trayIcon = nullptr;
    bool forceQuit = false;
    bool sessionShutdown = false;
    // 运行期间缓存的最新日报内容：关机时不能拉起 git 进程，直接用缓存落盘。
    QString cachedDailyReportContent;
    QElapsedTimer dailyReportCacheClock;
    QWidget *centralWidget;
    QHBoxLayout *mainLayout; // Horizontal: Nav + Stack
    QListWidget *navWidget;
    QStackedWidget *stackedWidget;
    QWidget *modbusPageWidget;
    QWidget *serialPageWidget;
    QWidget *gitPageWidget;
    QWidget *simulatorPageWidget;
    QWidget *hmiTestPageWidget = nullptr;
    QWidget *tcpAssistantPageWidget;
    QWidget *performancePageWidget;
    QWidget *inputQuickerPageWidget;
    QWidget *lifeAssistantPageWidget;
    LifeAssistantWidget *lifeAssistant = nullptr;

    // --- Modbus Widgets ---
    // Register Map Tables
    QTabWidget *tabRegisterMaps;
    QTableWidget *tblAGV;
    QTableWidget *tblRobot;
    QPushButton *btnSearchMap;
    QDialog *dlgFindMap = nullptr;
    QLineEdit *txtFindMap = nullptr;
    QRadioButton *radFindMapCurrent = nullptr;
    QRadioButton *radFindMapAll = nullptr;
    QLabel *lblFindMapStatus = nullptr;
    QShortcut *shortcutFindMap = nullptr;
    QString findMapLastQuery;
    bool findMapLastAll = false;
    int findMapGroup = -1;
    int findMapTab = -1;
    int findMapRow = -1;
    int findMapCol = -1;
    QPushButton *btnExportRegisterMap;
    QPushButton *btnImportRegisterMap;
    QPushButton *btnImportStandardFile;
    QCheckBox *chkAutoReadOnMapClick;
    QCheckBox *chkAutoWriteOnMapClick;
    void setupRegisterTable(QTableWidget *table);
    void applyRegisterMapRowStyle(QTableWidget *table, int row);
    void applyRegisterMapTableStyles(QTableWidget *table);
    void onRegisterTableCellClicked(int row, int column);
    void onRegisterTabChanged(int index);   // Tab switch handler
    void onRegisterTableChanged(int row, int column); // Auto-save handler
    void onRegisterMapContextMenu(const QPoint &pos);
    void saveRegisterTables();
    void loadRegisterTables();
    void onExportRegisterMapClicked();
    void onImportRegisterMapClicked();
    void onSearchMapClicked();
    void onFindMapNext();
    void showRegisterMapFindHit(int group, int tab, int row, int col);

    // Connection
    QLabel *lblIP;
    QComboBox *cmbIP; // Changed from QLineEdit to QComboBox
    QLabel *lblPort;
    QLineEdit *txtPort;
    QLabel *lblSlaveID;
    QLineEdit *txtSlaveID;
    QLabel *lblTimeout;
    QSpinBox *spinTimeout;
    QLabel *lblRetries;
    QSpinBox *spinRetries;
    QLabel *lblStatus;
    QLabel *lblStatusText;
    QPushButton *btnConnect;
    QPushButton *btnDisconnect;

    // Read
    QLabel *lblReadStartAddr;
    QSpinBox *spinReadStartAddr;
    QLabel *lblReadQuantity;
    QSpinBox *spinReadQuantity;
    QCheckBox *chkContinuousRead;
    QLabel *lblReadInterval;
    QSpinBox *spinReadInterval;
    QLabel *lblDisplayFormat;
    QComboBox *cmbDisplayFormat;
    QPushButton *btnReadCoils;
    QPushButton *btnReadInputs;
    QPushButton *btnReadHoldingRegisters;
    QPushButton *btnReadInputRegisters;

    // Write
    QLabel *lblWriteStartAddr;
    QSpinBox *spinWriteStartAddr;
    QLabel *lblWriteQuantity;
    QSpinBox *spinWriteQuantity;
    QLabel *lblWriteValue;
    QSpinBox *spinWriteValue;
    QCheckBox *chkWriteCoil;
    QLabel *lblWriteValues;
    QLineEdit *txtWriteValues;
    QLabel *lblWriteFormat;
    QComboBox *cmbWriteFormat;
    QPushButton *btnWriteSingleCoil;
    QPushButton *btnWriteSingleRegister;
    QPushButton *btnWriteMultipleCoils;
    QPushButton *btnWriteMultipleRegisters;

    // Modbus Output
    QTextEdit *txtResult;
    QTextEdit *txtLog;
    QPushButton *btnClearLog;

    // --- Serial Widgets ---
    QLabel *lblSerialPort;
    QComboBox *cmbSerialPort;
    QPushButton *btnRefreshPorts;
    QLabel *lblBaudRate;
    QComboBox *cmbBaudRate;
    QLabel *lblDataBits;
    QComboBox *cmbDataBits;
    QLabel *lblParity;
    QComboBox *cmbParity;
    QLabel *lblStopBits;
    QComboBox *cmbStopBits;
    
    QPushButton *btnSerialOpen;
    QPushButton *btnSerialClose;
    QLabel *lblSerialStatus;

    QCheckBox *chkHexSend;
    QCheckBox *chkHexDisplay;
    
    QTextEdit *txtSerialRecv;
    QTextEdit *txtSerialSend;
    QPushButton *btnSerialSend;
    QPushButton *btnSerialClearRecv;

    // --- Git Widgets ---
    QComboBox *cmbGitDir;  // Changed from QLineEdit
    QPushButton *btnGitSelectDir;
    QPushButton *btnGitOpenDir = nullptr;
    QPushButton *btnGitClone = nullptr;
    QPushButton *btnGitRemoveHistory;
    QComboBox *cmbGitRepoMain = nullptr;
    QLineEdit *txtGitRepoAlias = nullptr;
    QTableWidget *tblGitGoals;
    QLineEdit *gitGoalSearch = nullptr;
    QComboBox *gitGoalFilter = nullptr;
    QLabel *gitGoalEmpty = nullptr;
    QPushButton *gitGoalAddChild = nullptr;
    QPushButton *gitGoalStart = nullptr;
    QPushButton *gitGoalEdit = nullptr;
    QLabel *lblGitCurrentBranch;
    QLabel *lblGitMainAheadHint = nullptr;
    QComboBox *cmbGitBranches;
    QPushButton *btnGitRefreshBranches;
    QPushButton *btnGitApplyMainOntoFeature = nullptr;
    QPushButton *btnGitQuickBranchSwitch = nullptr;
    QPushButton *btnGitCreateBranch; // 新增：创建分支按钮
    QPushButton *btnGitDeleteBranch; // 新增：删除分支按钮
    QLineEdit *txtGitCommitMsg;
    QPushButton *btnGitAiCommitMsg = nullptr;
    QPushButton *btnGitAskDeepSeek = nullptr;
    DeepSeekClient *deepSeekClient = nullptr;
    DeepSeekClient *deepSeekHelpClient = nullptr;
    bool gitAiCommitPendingConfirm = false;
    bool scpTransferPendingAiCommit = false;
    QPushButton *btnGitCommit;
    QPushButton *btnGitPush;
    QComboBox *cmbGitRemote; // Added for remote selection
    QPushButton *btnGitSmartSync = nullptr;
    QPushButton *btnGitStatus;
    QPushButton *btnGitDiff;
    QPushButton *btnGitFetch;
    QPushButton *btnGitMoreOps = nullptr;
    QAction *actGitPull = nullptr;
    QAction *actGitRemoteProtocol = nullptr;
    QCheckBox *chkGitAutoFetch = nullptr;
    QCheckBox *chkGitAutoPushAfterCommit = nullptr;
    QLabel *lblGitPendingStatus = nullptr;
    QTimer *gitPendingStatusTimer = nullptr;
    QTimer *gitPendingBlinkTimer = nullptr;
    QTimer *uiScaleTimer = nullptr;
    bool gitPendingBlinkOn = false;
    bool gitPendingAlertActive = false;
    QString gitPendingLastTraySignature;
    QStringList gitPendingEntries; // 状态栏紧凑显示的待处理仓库（如“仓库名（未提交 · 未推送 2）”）
    QStringList gitPendingPaths;   // 与 gitPendingEntries 一一对应的仓库绝对路径
    int gitPendingShownCount = 0;  // 当前状态栏完整显示了多少个仓库
    QLabel *lblGitNetworkStatus = nullptr;
    QProgressBar *barGitNetworkBusy = nullptr;
    QPushButton *btnGitCancelNetwork = nullptr;
    QPushButton *btnGitStash;
    QPushButton *btnGitStashPop = nullptr; // 已并入 Stash 菜单
    QPushButton *btnGitAutoDiffReminder;
    QComboBox *cmbHmiTestLayer = nullptr;
    QLineEdit *txtHmiTestRepo = nullptr;
    QLineEdit *txtHmiTestSimRoot = nullptr;
    QLineEdit *txtHmiTestBackend = nullptr;
    QPushButton *btnHmiTestRun = nullptr;
    QPushButton *btnHmiTestStop = nullptr;
    QTextEdit *txtHmiTestLog = nullptr;
    QProcess *hmiTestProcess = nullptr;
    QByteArray hmiTestOutput;
    QPushButton *btnGitExeReminderCheckNow = nullptr;
    QPushButton *btnWinDeploy = nullptr;
    QSpinBox *spinGitDiffIntervalMinutes;
    QComboBox *cmbGitHistory;
    QPushButton *btnGitRefreshLog;
    QPushButton *btnGitCherryPick = nullptr;
    QPushButton *btnGitReset;
    QPushButton *btnGitSoftReset; // <--- 新增
    QTextEdit *txtGitLog;
    QLineEdit *txtGitCmdInput = nullptr;
    QLabel *lblGitConsoleCwd = nullptr;
    QStringList gitConsoleHistory;
    int gitConsoleHistoryIndex = -1;
    QComboBox *cmbScpTargetIp;
    QLineEdit *txtScpPassword;
    QPushButton *btnScpTransfer;
    QPushButton *btnScpUseBackup = nullptr;
    QPushButton *btnScpRunRemote = nullptr;
    QPushButton *btnScpOpenRunLogs = nullptr;
    QProcess *remoteRunProcess = nullptr;
    QFile *remoteRunLogFile = nullptr;
    QString remoteRunLogPath;
    QString remoteRunExecutable;
    QString remoteRunTargetIp;
    QString remoteRunPassword;
    QByteArray remoteRunPendingBytes;
    bool remoteRunStopRequested = false;
    // 最近一次成功传输到目标设备的可执行文件名，供「运行远程进程」使用
    QString lastTransferredExecutable;
    QPushButton *btnRebootTarget;
    QPushButton *btnMonitorUsage;
    QLineEdit *txtMonitorProcess;
    QSpinBox *spinCpuThreshold;
    QSpinBox *spinMonitorInterval;
    QPushButton *btnApplyThreshold;
    double cpuThresholdValue;
    int lastKnownPid = -1; 
    bool ulimitSet = false;
    void runCrashDiagnostics(); 
    MonitorChart *chartCpu;
    MonitorChart *chartMem;
    QTimer *monitorTimer;
    QLabel *lblCpuUsage;
    QLabel *lblMemUsage;
    QLabel *lblFdUsage;
    QLabel *lblMalitlUsage;
    QString currentMonitoringProcess;
    int currentMonitoringPid;
    quint64 prevProcJiffies;
    quint64 prevTotalJiffies;
    bool hasPrevCpuSample;
    bool monitorSampleInFlight = false;
    int baselineFdCount = -1;
    int lastFdCount = -1;
    int lastMalitlCount = -1;
    QFile *monitorFile;
    QTextStream *monitorStream;
    QTimer *gitDiffReminderTimer;
    QTimer *gitNetworkTimeout = nullptr;
    QProcess *gitNetworkProcess = nullptr;
    bool gitNetworkBusy = false;
    bool gitNetworkUserCancelled = false;
    bool gitNetworkTimedOut = false;
    bool gitNetworkSuppressRetry = false;
    bool gitStartupCheckActive = false;
    bool gitStartupCheckAborted = false;
    QStringList gitNetworkLastArgs;
    QString gitNetworkLastWorkDir;
    int gitNetworkLastTimeoutMs = 30000;
    std::function<void(bool)> gitNetworkDoneCallback;
    std::function<void(bool)> gitNetworkLastDoneCallback;
    bool gitDiffReminderEnabled = true;
    bool gitAutoFetchEnabled = false;
    bool gitAutoPushAfterCommitEnabled = true;
    QHash<QString, QSet<QString>> gitGoalCollapsedByRepo;
    bool gitRepoMetaRefreshing = false;

    // --- Logic Objects ---
    
    // Modbus
    QTcpSocket *tcpSocket;
    QTimer *continuousTimer;
    quint16 transactionId;
    
    struct ReadParams {
        quint8 functionCode;
        quint16 startAddress;
        quint16 quantity;
    } currentReadParams;

    enum DisplayFormat {
        FormatDecimal = 0,
        FormatHex = 1,
        FormatBinary = 2,
        FormatFloat = 3,
        FormatDouble = 4,
        FormatString = 5
    };
    DisplayFormat displayFormat;
    Float32WordOrder float32WordOrder;
    Float64WordOrder float64WordOrder;

    // --- Simulator Members ---
    ModbusSlave *simMainDevice; // port 5020
    ModbusSlave *simAGVDevice;  // port 5021

    // Simulator UI
    QPushButton *btnSimStartMain;
    QPushButton *btnSimStopMain;
    QPushButton *btnSimStartAGV;
    QPushButton *btnSimStopAGV;
    QLabel *lblSimMainStatus;
    QLabel *lblSimAGVStatus;
    // Bind address/ports editable
    QLineEdit *txtSimBindIP;    // e.g. 0.0.0.0 or 127.0.0.1
    QLineEdit *txtSimMainPort;  // main device port
    QLineEdit *txtSimAGVPort;   // agv device port
    QLineEdit *simAddrEdit;
    QLineEdit *simValueEdit;
    QPushButton *btnSimSetReg;
    QComboBox *simDeviceSelect;
    QSpinBox *simBitIndex;
    QCheckBox *simBitValue;
    QPushButton *btnSimSetBit;
    QTabWidget *tabSimRegisterMaps;
    QTableWidget *tblSimMain;
    QTableWidget *tblSimAGV;
    QPushButton *btnSimWriteValues;
    QPushButton *btnSimRandomValues;
    QPushButton *btnSimRandomAndWrite;
    QPushButton *btnSimAddCyclicTimer; // 添加此行
    QPushButton *btnSimSaveScene;
    QPushButton *btnSimLoadScene;
    QTextEdit *txtSimScript;
    QPushButton *btnSimRunScript;
    QPushButton *btnSimStopScript;
    QTextEdit *txtSimLog;
    QCheckBox *chkSimLogShowHeartbeat = nullptr;
    QPushButton *btnSimClearLog = nullptr;
    QPushButton *btnExportHistory;
    QTabWidget *tabSimTools; // 新增：模拟器子功能Tab

    // register history: simple in-memory list of JSON objects
    QVector<QJsonObject> registerHistory;
    QMap<QString, QMap<quint16, quint16>> simLastReadValues;
    QTimer *simWriteRefreshTimer = nullptr;
    QHash<QTableWidget *, QSet<quint16>> simPendingWriteAddrs;
    QHash<QTableWidget *, QSet<quint16>> simHeartbeatAddrs;
    bool simLogShowHeartbeat = false;
    bool simHeartbeatUpdating = false;
    QTimer *simHeartbeatSaveTimer = nullptr;
    // address -> primary row (Address column match)
    QHash<QTableWidget *, QHash<quint16, int>> simAddrToRow;
    // address -> rows whose multi-word span covers this address
    QHash<QTableWidget *, QHash<quint16, QVector<int>>> simAddrTouchRows;
    // Fault injection controls
    QSpinBox *spinSimDelayMs;
    QDoubleSpinBox *spinSimDropProb;
    QLineEdit *txtInjectFunc;     // function code to inject
    QLineEdit *txtInjectFuncCode; // exception code for function
    QLineEdit *txtInjectAddr;     // address to inject
    QLineEdit *txtInjectAddrCode; // exception code for address

    // Serial
    QSerialPort *serialPort;

    // Helpers
    void sendModbusRequest(quint8 functionCode, quint16 startAddress, quint16 quantity,
                           const QVector<quint16> &values = QVector<quint16>());
    void parseModbusResponse(const QByteArray &response);
    QString formatValue(quint16 value, bool isBit = false) const;
    void logMessage(const QString &message, bool isError = false); // Logs to Modbus log
    void logSerialMessage(const QString &message); // Logs to Serial log or status
    void updateConnectionStatus(bool connected);
    void updateSerialStatus(bool connected);
    bool runGitCommand(const QStringList &args, bool allowAutoPush = true); // Git helper, returns true on exit 0
    /** Run a non-git command in the current Git console cwd. */
    bool runShellCommand(const QStringList &args);
    /** Absolute path of the currently selected Git repo, or empty on error. */
    QString currentGitWorkDir(QString *errorOut = nullptr) const;
    /** Parse console line: git subcommand (optional leading "git") or a raw shell command. */
    QStringList parseGitConsoleCommand(const QString &rawLine, QString *errorOut = nullptr,
                                       bool *isGitCommand = nullptr) const;
    /** Capture git stdout (decoded). Returns false on start/timeout/non-zero exit. */
    bool captureGitOutput(const QString &workDir, const QStringList &args, QString *stdoutOut,
                          QString *stderrOut = nullptr, int timeoutMs = 30000) const;
    /** Build status + diffs + recent log for DeepSeek commit-message prompt. */
    QString collectUncommittedContextForAi(const QString &workDir, QString *errorOut = nullptr) const;
    /** System prompt for AI commit message (includes external-report writing rules). */
    QString commitMsgSystemPrompt() const;
    QString sanitizeAiCommitMessage(const QString &content) const;
    QString applyAiCommitMessage(const QString &content);
    QString fallbackScpCommitMessage() const;
    bool requestAiCommitThenContinueScp(const QString &workDir);
    void commitThenContinueScpTransfer(const QString &commitMsg);
    void continueScpSearchAndTransfer();
    QString scpDeployBackupRoot(const QString &repoDir) const;
    void pruneScpDeployBackups(const QString &backupRoot, int maxKeep = 5);
    void backupRemoteDeployFileThenContinue(const QString &repoDir, const QString &targetIp,
                                            const QString &password, const QString &fileName,
                                            const std::function<void()> &thenContinue);
    void startScpStopAndUpload(const QString &repoDir, const QString &targetIp,
                               const QString &password, const QString &fileName,
                               const QString &latestFile);
    /** 把远程运行输出按纯文本追加到 Git 输出面板（保留缩进，不做 HTML 解析）。 */
    void appendRemoteRunText(const QString &text);
    /** 汇总远程运行字节流：按行解码显示，flushAll 为 true 时输出剩余半行。 */
    void handleRemoteRunBytes(const QByteArray &data, bool flushAll);
    /** 远程运行结束/启动失败后的收尾：关闭日志、还原按钮、打印摘要。 */
    void finalizeRemoteRun(int exitCode, QProcess::ExitStatus status, const QString &note);
    /** 本机保存远程运行输出的目录（remote_run_logs）。 */
    QString remoteRunLogDir() const;
    /** Build Git console + repo snapshot for DeepSeek “what next” help. */
    QString collectGitHelpContextForAi(const QString &workDir) const;
    void setGitAiCommitBusy(bool busy);
    void setGitAskDeepSeekBusy(bool busy);
    void showDeepSeekGitHelpDialog(const QString &advice);
    void runGitNetworkCommand(const QStringList &args, int timeoutMs = 30000,
                              const std::function<void(bool ok)> &done = {},
                              const QString &workDirOverride = QString());
    void bumpGitNetworkIdleTimer();
    void stopGitNetworkProcess();
    void setGitNetworkBusy(bool busy, const QString &statusText = QString());
    void finishGitNetworkCommand(bool ok, const QString &stdoutText, const QString &stderrText);
    void offerGitNetworkRetry(const QString &reason);
    void refreshGitBranchesLocal();
    bool runGitLoggedInDir(const QString &workDir, const QStringList &args, int timeoutMs = 30000);
    bool gitRevExists(const QString &workDir, const QString &rev) const;
    bool gitRebaseInProgress(const QString &workDir) const;
    bool gitSequencerInProgress(const QString &workDir, QString *kindOut = nullptr) const;
    bool gitCommitIsAncestorOfHead(const QString &workDir, const QString &commit) const;
    int gitMainUniqueCommitCount(const QString &repoDir, const QString &featureBranch) const;
    QStringList gitMainUniqueCommitLines(const QString &repoDir, const QString &featureBranch,
                                         int maxLines = 8) const;
    QString comboSelectedLocalBranch() const;
    QString gitFeatureBranchForMainSync(const QString &repoDir) const;
    void updateGitApplyMainFromMainUi();
    void maybePromptApplyMainAfterCheckout(const QString &featureBranch);
    bool applyMainChangesOntoFeatureBranch(const QString &featureBranch, bool skipConfirm = false);
    void updateGitConsoleCwdLabel();
    bool isGitAutoFetchEnabled() const;
    bool isGitAutoPushAfterCommitEnabled() const;
    void loadGitNetworkSettings();
    void saveGitNetworkSettings();
    void loadHmiTestSettings();
    void saveHmiTestSettings();
    void appendHmiTestLogHtml(const QString &html);
    void flushHmiTestLog(int exitCode, QProcess::ExitStatus status);
    void showHmiTestPage();
    void refreshGitPendingStatusBar();
    /** 按状态栏当前宽度排布待处理仓库文本：能放几个放几个，放不下的汇总为“另有 N 仓”。 */
    void applyGitPendingStatusLayout();
    /** 状态栏放不下时点击“另有 N 仓”弹出的剩余仓库菜单。 */
    void showGitPendingOverflowMenu();
    void setGitPendingAlertActive(bool active);
    void applyGitPendingBlinkStyle();
    void maybeNotifyGitPendingTray(bool hasPending, const QString &body);
    void maybeAutoPushAfterCommit();
    bool gitHasUncommittedChanges(const QString &workDir) const;
    /** Untracked or worktree-dirty (not fully staged). */
    bool gitHasUnstagedChanges(const QString &workDir) const;
    /** Staging review gate: dialog + selective git add. Returns false if cancelled/refused. */
    bool gitStageWithReview(const QString &workDir);
    /** Add or update remote; reuses an existing remote that already points at url. */
    bool ensureGitRemoteConfigured(const QString &workDir, const QString &remoteName,
                                   const QString &url, QString *usedNameOut = nullptr);
    /** True if index contains blocked paths (e.g. *.log). */
    bool gitStagedHasBlockedPaths(const QString &workDir, QStringList *blockedOut = nullptr) const;
    int gitUnpushedCommitCount(const QString &workDir) const;
    /** 本地相对上游落后的提交数（远程领先）；无上游则返回 0。 */
    int gitBehindCommitCount(const QString &workDir) const;
    /** 返回 (仓库绝对路径, 提示行) 列表，按记忆路径顺序。 */
    QList<QPair<QString, QString>> collectGitPendingExitItems() const;
    /** 记忆列表中存在且为 Git 仓库的绝对路径（去重，保序）。 */
    QStringList rememberedGitRepoPaths() const;
    /** 返回远程领先本地的仓库列表，按记忆路径顺序。 */
    QList<QPair<QString, QString>> collectRemoteAheadItems() const;
    void focusGitPendingRepo(const QString &repoDir);
    bool confirmExitDespiteGitPending();
    /** 对有未推送提交的仓库逐个 git push。 */
    void pushAllUnpushedRepos(const QStringList &repoDirs);
    /** 启动后若远程领先本地则弹窗提示处理。 */
    void promptRemoteAheadOnOpen();
    /** 启动时对全部记忆仓库 fetch，再检查远程是否领先。 */
    void startStartupRemoteCheck();
    /** 按队列逐个 fetch；failedPaths 为已失败的绝对路径。 */
    void continueStartupRemoteCheck(const QStringList &repos, int index,
                                    const QStringList &failedPaths);
    /** 启动 fetch 失败时提示；返回 true 表示用户要重试失败项。 */
    bool promptStartupFetchFailed(const QStringList &failedPaths);
    /** 对给定仓库逐个 git pull，将远程领先同步到本地。 */
    void pullAllRemoteAheadRepos(const QStringList &repoDirs);
    void saveGitHistory(const QString &dir);
    void loadGitHistory();
    void removeGitHistoryPath(const QString &dir);
    void applyGitHistoryToCombo(const QStringList &history, const QString &selectPath = QString(),
                                bool activateRepo = true);
    void refreshGitRepoMetaTable();
    QString gitRepoAlias(const QString &repoDir) const;
    void saveGitRepoAlias(const QString &repoDir, const QString &alias);
    void removeGitRepoAlias(const QString &repoDir);
    QString gitRepoDisplayName(const QString &repoDir) const;
    QString gitRepoMainProjectPath() const;
    void setGitRepoMainProject(const QString &repoDir);
    QString gitRepoMainGoalId() const;
    void setGitRepoMainGoalId(const QString &goalId);
    QStringList fetchTodayCommitSubjects(const QString &workDir) const;
    bool isGitRepository(const QString &workDir) const;
    QString buildDailyReportContent(QString *errorOut = nullptr, bool showUiWarnings = true);
    void finishDailyReportCopy(const QString &content);
    QString dailyReportDocsDir() const;
    QString dailyReportFilePath() const;
    bool saveDailyReportToDocs(const QString &content);
    void tryAutoSaveDailyReport();
    QString gitGoalsRepoKey(const QString &repoDir) const;
    QList<GitWorkGoal> loadGitGoals(const QString &repoDir) const;
    void saveGitGoals(const QString &repoDir, const QList<GitWorkGoal> &goals);
    void refreshGitGoalsTable();
    bool editGitWorkGoalDialog(GitWorkGoal &goal, const QList<GitWorkGoal> &allGoals, const QString &excludeGoalId = QString());
    QString gitGoalTitleById(const QList<GitWorkGoal> &goals, const QString &id) const;
    GitWorkGoal *gitGoalById(QList<GitWorkGoal> &goals, const QString &id);
    const GitWorkGoal *gitGoalById(const QList<GitWorkGoal> &goals, const QString &id) const;
    QString translateGoalTitleToEnglish(const QString &title);
    QString chineseTitleToPinyinSlug(const QString &title);
    QString slugifyBranchName(const QString &text) const;
    QString branchSlugFromTranslation(const QString &translated) const;
    void startAsyncGoalBranchTranslation(QObject *guard, const QString &title,
                                         QLineEdit *txtBranch, QLabel *statusLabel);
    bool splitGoalBranchCategory(const QString &fullBranch, QString &category, QString &namePart) const;
    QString buildGoalBranchName(const QString &category, const QString &namePart) const;
    QString suggestBranchNameFromTitle(const QString &title);
    bool gitBranchExists(const QString &repoDir, const QString &branchName) const;
    bool checkoutGitBranch(const QString &repoDir, const QString &branchName);
    bool createGitBranch(const QString &repoDir, const QString &branchName);
    QString detectDefaultMainBranch(const QString &repoDir,
                                    const QStringList &branchHints = QStringList()) const;
    QString resolveGitMainBranch(const QString &repoDir) const;
    /** Short hashes among the newest `limit` commits of `logRef` that are NOT reachable
     *  from the main branch (local `<main>` and `origin/<main>` taken together).
     *  Empty logRef = HEAD. `ok` reports whether git actually answered, so callers can
     *  tell "none differ" from "main branch ref not found". */
    QStringList gitCommitsNotOnMainBranch(const QString &repoDir, const QString &logRef,
                                          const QString &mainBranch, int limit,
                                          bool *ok = nullptr) const;
    /** Raw "hash - date : subject (author)" text of a history entry, free of any
     *  display-only decoration (◆ marker etc.). */
    QString gitHistoryEntryText(int index) const;
    void syncGitMainBranchSetting(const QString &repoDir);
    void activateGitRepo(const QString &repoDir, bool fetchRemote = false);
    void deferredGitRepoInit();
    void loadGitDiffReminderSettings();
    void saveGitDiffReminderSettings();
    void applyGitDiffReminderEnabled(bool enabled);
    /** Latest deployable executable under workDir. If allowRunningApp is false, skips the
     *  currently running application binary (for SCP). Reminder should pass true. */
    QFileInfo findLatestDeployExecutable(const QString &workDir, bool allowRunningApp = false) const;
    void rememberDeployExecutableBaseline(const QString &repoDir, const QFileInfo &fi);
    bool hasDeployExecutableBaseline(const QString &repoDir) const;
    bool deployExecutableNewerThanBaseline(const QString &repoDir, const QFileInfo &fi) const;
    QString gitCheckedOutBranch(const QString &repoDir) const;
    QStringList gitBranchHintLinesFromCombo() const;
    bool branchNameInBranchHints(const QStringList &hints, const QString &name) const;
    bool selectGitBranchInCombo(const QString &branchName);
    void saveGitMainBranchSetting(const QString &repoDir, const QString &branchName);
    QString gitWorktreePathUsingBranch(const QString &repoDir, const QString &branchName) const;
    void fillAncestorStartDates(QList<GitWorkGoal> &goals, const QString &goalId, const QString &dateStr);
    bool promptGitGoalStartDialog(const QString &goalTitle, QString &branchName, bool &createBranch);
    QString normalizeLocalBranchRef(const QString &branchRef) const;
    int markGoalsCompletedForDeletedBranches(const QString &repoDir);
    void syncChildGoalEndDatesFromParents(QList<GitWorkGoal> &goals);
    bool syncParentStartDatesFromLeaves(QList<GitWorkGoal> &goals);
    void appendGitGoalTableRow(const QString &mainBranch, const GitWorkGoal &g,
                               const QList<GitWorkGoal> &allGoals, int depth,
                               bool hasChildren);
    void installGitGoalCellContextMenuForwarder(QWidget *widget);
    void switchGitGoalTargetBranchFromRow(int row);
    void copyGitGoalSelection();
    enum class GitGoalBranchHighlight {
        None,
        CurrentBranch,
        TargetBranch,
        Both
    };
    GitGoalBranchHighlight gitGoalBranchHighlight(const GitWorkGoal &goal) const;
    void applyGitGoalRowBranchHighlight(int row, GitGoalBranchHighlight highlight);
    void updateGitGoalBranchHighlights();
    void filterGitGoals();
    void addGitGoal(const QString &parentId);
    void updateGitGoalActions();
    QSet<QString> &gitGoalCollapsedIdsForRepo(const QString &repoDir);
    QString formatDifficultyStars(int starCount) const;
    QPixmap gitDifficultyStarPixmap(int starCount, int starSize = 14) const;
    QDate gitGoalEffectiveStartDate(const GitWorkGoal &goal, const QList<GitWorkGoal> &goals) const;
    int gitBranchDiffLineCountVsMain(const QString &repoDir, const QString &branchRef,
                                     const QString &mainBranch) const;
    bool syncGoalDifficultyFromDiffLines(const QString &repoDir, const QString &mainBranch, QList<GitWorkGoal> &goals);
    void collectGitGoalDescendantIds(const QString &parentId, const QList<GitWorkGoal> &goals,
                                     QStringList &outIds) const;
    void collectGitGoalLeafDescendantIds(const QString &parentId, const QList<GitWorkGoal> &goals,
                                         QStringList &outIds) const;
    bool gitGoalHasChildren(const QString &goalId, const QList<GitWorkGoal> &goals) const;
    int gitGoalDisplayDifficulty(const GitWorkGoal &goal, const QList<GitWorkGoal> &goals) const;
    bool isGitSubGoalCompleted(const GitWorkGoal &goal) const;
    GitRootProgressInfo calcRootGoalProgress(const GitWorkGoal &root,
                                             const QList<GitWorkGoal> &goals) const;
    bool isRegisterMapRowEmpty(const QTableWidget *table, int row) const;
    void ensureRegisterMapEditableTailRow(QTableWidget *table);
    void copyRegisterMapSelection(QTableWidget *table);
    void pasteRegisterMapFromClipboard(QTableWidget *table, int startRow, int startColumn);
    void setupSimulatorRegisterTable(QTableWidget *table);
    void ensureSimHeartbeatItem(QTableWidget *table, int row);
    void refreshSimHeartbeatColumn(QTableWidget *table);
    void saveSimHeartbeatSettings();
    void loadSimHeartbeatSettings();
    QJsonArray simHeartbeatAddrsToJson(QTableWidget *table) const;
    void applySimHeartbeatAddrsFromJson(QTableWidget *table, const QJsonArray &arr);
    void setSimHeartbeatRow(QTableWidget *table, int row, bool on);
    bool isSimHeartbeatAddress(QTableWidget *table, quint16 addr) const;
    void syncSimulatorTablesFromMaps();
    void rebuildSlaveReadbackMaps();
    void setRegisterMapReadbackForWriteAddr(QTableWidget *mapTable, quint16 writeAddr, quint16 readbackAddr);
    int findSimRowByAddress(QTableWidget *table, quint16 addr) const;
    int simOwnerRowForAddress(QTableWidget *table, quint16 addr) const;
    QString simCommentForAddress(QTableWidget *table, quint16 addr, int row) const;
    QString decodeSimWordsForLog(QTableWidget *table, int row, const QVector<quint16> &words,
                                 const QString &fmtOverride = QString()) const;
    QString formatSimRegisterLogBody(QTableWidget *table, ModbusSlave *slave,
                                     const QVector<QPair<quint16, quint16>> &ops,
                                     bool isWrite,
                                     const QSet<quint16> *changedAddrs = nullptr) const;
    void rebuildSimAddrIndex(QTableWidget *table);
    void rebuildSimRowStates(QTableWidget *table);
    void handleRegisterOps(ModbusSlave *senderDevice, const QVector<QPair<quint16, quint16>> &ops,
                           const QString &opType);
    void onSimRandomAndWriteClicked();
    void onSimSaveSceneClicked();
    void onSimLoadSceneClicked();
    void onSimExportCsvClicked();
    void onSimImportCsvClicked();
    void onSimRunScriptClicked();
    void onSimStopScriptClicked();
    void onSimClearLogClicked();
    void onSimRandomAndWriteClicked_v2(); // unused but keeping to maintain structure if needed
    void onSimTableRowChanged(int row, int column);
    void onSimPopulateFloats();
    void onSimShowBitEditor(QTableWidget *table, int row);
    void onSimCellDoubleClicked(int row, int column);
    void onSimAddCyclicTimerClicked();
    void onSimRemoveCyclicTimerClicked();
    void onSimToggleWaveChannelClicked();
    void onSimWaveChannelContextMenu(const QPoint &pos);
    void onSimWaveTypeChanged(const QString &type); // 新增
    void onSimStopAllWaveformsClicked(); // 新增
    void onSimTimerTick();
    void onSimGenerateReportClicked();
    void refreshSimRowDisplay(QTableWidget *table, int row);
    void refreshSimMultiWordRows(QTableWidget *table, int startRow);
    void refreshSimTableForAddr(QTableWidget *table, quint16 addr);
    void flushPendingSimWriteRefresh();
    void setSimRowEnabled(QTableWidget *table, int row, bool enabled);
    void loadModbusFloatOrderSettings();
    void saveModbusFloatOrderSettings();
    void applyFloatWordOrderToSimulatorTables();
    void showModbusFloatOrderDialog();
    QPair<quint16, quint16> encodeFloat32Words(float value) const;
    float decodeFloat32Words(quint16 w0, quint16 w1) const;
    void encodeFloat64Words(double value, quint16 &w0, quint16 &w1, quint16 &w2, quint16 &w3) const;
    double decodeFloat64Words(quint16 w0, quint16 w1, quint16 w2, quint16 w3) const;
    bool writeFloat32ToSlave(ModbusSlave *slave, quint16 addr, float value);
    float readFloat32FromSlave(ModbusSlave *slave, quint16 addr) const;
    bool writeFloat64ToSlave(ModbusSlave *slave, quint16 addr, double value);
    double readFloat64FromSlave(ModbusSlave *slave, quint16 addr) const;

    // --- TCP Assistant Slots ---
    void onTcpConnectClicked();
    void onTcpDisconnectClicked();
    void onTcpSendClicked();
    void onTcpModeChanged(int index);
    void onTcpServerNewConnection();
    void onTcpClientConnected();
    void onTcpClientDisconnected();
    void onTcpReadyRead();
    void onTcpCyclicTimerTick();
    void onTcpClearRecvClicked();

    struct CyclicTimer {
        QString device; // "Main" or "AGV"
        quint16 addr;
        QString type; // UI labels: 正弦波/方波/三角波/锯齿波/随机/来回增减
        double maxValue = 1000.0;
        double minValue = 0.0;
        double period = 1.0; // seconds
        double elapsedSec = 0.0; // real-time phase base while active
        qint64 lastUiMs = 0;   // wall-clock ms; 0 = never refreshed
        qint64 lastLogMs = 0;  // wall-clock ms; 0 = never logged
        bool active = false;
        int cachedRow = -1;
        QString cachedFmt;
        bool cacheValid = false;
    };
    QList<CyclicTimer> simCyclicTimers;
    QTimer *simTickTimer = nullptr;
    QElapsedTimer simWaveClock;
    qint64 simWaveLastMs = -1;

    // UI Widgets for Waveform Configuration
    QComboBox *cmbWaveDevice;
    QSpinBox *spinWaveAddr;
    QComboBox *cmbWaveType;
    QDoubleSpinBox *spinWaveMax;
    QDoubleSpinBox *spinWaveMin;
    QDoubleSpinBox *spinWavePeriod;
    QTableWidget *tblWaveChannels;
    QPushButton *btnWaveAdd;
    QPushButton *btnWaveStopAll;
    int waveFormEditingIndex = -1;

    QList<QTimer*> scriptTimers;
    QMap<quint16, QTimer*> cyclicTimers;

    // 模拟器表格显示的格式缓存：Key=tablePtr, Value=Map<row, formatString>
    QMap<QTableWidget*, QMap<int, QString>> simTableFormats;
    // String 格式占用的寄存器数：Key=tablePtr, Value=Map<row, registerCount>
    QMap<QTableWidget*, QMap<int, int>> simTableStringLengths;
    // 被 32-bit 显示占用并禁用的行：Key=tablePtr, Value=Map<lockedRow, ownerRow>
    QMap<QTableWidget*, QMap<int, int>> simDisabledRowsOwner;

    // TCP Assistant Widgets
    QComboBox *cmbTcpMode;
    QLabel *lblTcpLocalIP;
    QLineEdit *txtTcpLocalPort;
    QLineEdit *txtTcpRemoteIP;
    QLineEdit *txtTcpRemotePort;
    QPushButton *btnTcpConnect;
    QPushButton *btnTcpDisconnect;
    QLabel *lblTcpStatus;
    QTextEdit *txtTcpRecv;
    QTextEdit *txtTcpSend;
    QCheckBox *chkTcpHexRecv;
    QCheckBox *chkTcpHexSend;
    QCheckBox *chkTcpCyclicSend;
    QSpinBox *spinTcpInterval;
    QPushButton *btnTcpSend;
    QPushButton *btnTcpClearRecv;
    
    QTcpServer *tcpServer;
    QTcpSocket *tcpAssistantSocket; // For Client or the connected client for Server
    QTimer *tcpCyclicTimer;

    // History
    static const int MAX_HISTORY = 10;
    QString lastScenePath; // 添加此行

    // --- Performance Monitor Widgets ---
    QPushButton *btnTogglePerfMonitor;
    MonitorChart *chartLocalCpu;
    MonitorChart *chartLocalMem;
    QLabel *lblLocalCpu;
    QLabel *lblLocalMem;
    QTextEdit *txtPerfLog;
    QTimer *perfTimer;
    quint64 lastTotalUser, lastTotalUserLow, lastTotalSys, lastTotalIdle;
    bool hasLastPerfSample;
};

#endif // MAINWINDOW_H
