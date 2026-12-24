#include "lifeassistantwidget.h"
#include "todoboard.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QMessageBox>
#include <QProcess>
#include <QDebug>
#include <QDate>
#include <QSettings>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QTableWidgetItem>
#include <QHeaderView>
#include <QCheckBox>
#include <QTimeEdit>
#include <QComboBox>
#include <QSplitter>
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QUrl>
#include <QMenu>
#include <QAction>
#include <QCompleter>
#include <QFile>
#include <QDir>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QUrl>
#include <QTextCharFormat>
#include <QMenu>
#include <QAction>
#include <QFileInfo>
#include <QShowEvent>
#include <QHideEvent>
#include <QSignalBlocker>
#include <QGridLayout>
#include <QFileDialog>
#include <QTextStream>
#include <QScrollBar>
#include <algorithm>

#include <QDateTime>
#ifdef Q_OS_WIN
#include <windows.h>
#include <psapi.h>
#endif

LifeAssistantWidget::LifeAssistantWidget(QWidget *parent)
    : QWidget(parent), isPicking(false), isCurrentDayWorkday(true)
{

    // 初始化悬浮窗
    captureWin = new CaptureWindow();
    connect(captureWin, &CaptureWindow::procConfirmed, this, &LifeAssistantWidget::onProcessCaptured);
    connect(captureWin, &CaptureWindow::watchProcConfirmed, this, &LifeAssistantWidget::onWatchProcessCaptured);

    networkManager = new QNetworkAccessManager(this);
    connect(networkManager, &QNetworkAccessManager::finished, this, &LifeAssistantWidget::onHolidayDataReceived);

    QHBoxLayout *mainLayout = new QHBoxLayout(this);

    // 1. 侧边栏导航
    sidebarList = new QListWidget();
    sidebarList->setFixedWidth(180);
    sidebarList->setIconSize(QSize(32, 32));
    sidebarList->setStyleSheet(
        "QListWidget { background-color: #f2f2f7; border: none; border-right: 1px solid #e4e4e9; outline: 0; color: #3a3a3c; padding: 10px 8px; }"
        "QListWidget::item { height: 36px; margin: 1px 0; padding-left: 12px; border-radius: 8px; }"
        "QListWidget::item:hover { background-color: #e6e6ec; color: #1d1d1f; }"
        "QListWidget::item:selected { background-color: #007aff; color: #ffffff; font-weight: 600; }"
    );
    
    QListWidgetItem *itemWork = new QListWidgetItem("💼 工作助手");
    QListWidgetItem *itemTool = new QListWidgetItem("💻 电脑合理使用");
    QListWidgetItem *itemTodo = new QListWidgetItem("📝 待办便签");
    sidebarList->addItem(itemWork);
    sidebarList->addItem(itemTool);
    sidebarList->addItem(itemTodo);
    mainLayout->addWidget(sidebarList);

    // 2. 堆叠窗口
    stackedWidget = new QStackedWidget();
    mainLayout->addWidget(stackedWidget, 1);

    connect(sidebarList, &QListWidget::currentRowChanged, this, &LifeAssistantWidget::onSidebarChanged);

    // --- 页面 1: 工作助手 ---
    QWidget *workPage = new QWidget();
    QVBoxLayout *workPageLayout = new QVBoxLayout(workPage);
    stackedWidget->addWidget(workPage);

    QGroupBox *workSearchGroup = new QGroupBox("🔍 企业查询 (小巨人/专精特新)");
    QHBoxLayout *workSearchH = new QHBoxLayout(workSearchGroup);
    
    provinceCombo = new QComboBox();
    provinceCombo->addItems({"全部", "高新区", "天府新区", "武侯区", "双流区", "成都其他", "四川其他"}); 
    provinceCombo->setMinimumHeight(35);
    
    companySearchEdit = new QLineEdit();
    companySearchEdit->setPlaceholderText("输入企业名称关键字...");
    companySearchEdit->setMinimumHeight(35);
    
    QPushButton *workQueryBtn = new QPushButton("🚀 开始查询");
    workQueryBtn->setMinimumHeight(35);
    workQueryBtn->setStyleSheet("background-color: #007aff; color: white; border: 1px solid #007aff; border-radius: 8px; padding: 0 15px; font-weight: 600;");
    
    workSearchH->addWidget(new QLabel("地区:"));
    workSearchH->addWidget(provinceCombo, 1);
    workSearchH->addWidget(new QLabel("名称:"));
    workSearchH->addWidget(companySearchEdit, 3);
    workSearchH->addWidget(workQueryBtn, 1);
    workPageLayout->addWidget(workSearchGroup);

    workTable = new QTableWidget(0, 6);
    workTable->setHorizontalHeaderLabels({"企业名称", "所在地区", "核心技术/专利", "发展稳健度", "匹配度/岗位", "🔍 深度背调"});
    workTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    workTable->setAlternatingRowColors(true);
    workTable->setContextMenuPolicy(Qt::CustomContextMenu);

    connect(workTable, &QTableWidget::itemDoubleClicked, [this](QTableWidgetItem *item){
        if(!item || item->column() != 0) return; 
        QString companyName = item->text();
        QString url = QString("https://aiqicha.baidu.com/s?q=%1").arg(companyName);
        QDesktopServices::openUrl(QUrl(url));
    });

    connect(workTable, &QTableWidget::cellClicked, [this](int row, int col){
        if(col != 5) return; 
        QTableWidgetItem *nameItem = workTable->item(row, 0);
        QTableWidgetItem *fieldItem = workTable->item(row, 4);
        if(!nameItem || !fieldItem) return;

        QString company = nameItem->text();
        QString field = fieldItem->text();
        
        QString hrInfo = "【暂无符合嵌入式/QT方向的公开招聘信息】";
        if(field.contains("嵌入式软件")) {
            hrInfo = "🔥 招聘中：嵌入式软件工程师 (Linux/C++)\n要求：精通驱动开发，有QT实战经验。\n薪资：15k-30k";
        } else if(field.contains("QT上位机")) {
            hrInfo = "🔥 招聘中：QT高级开发工程师\n要求：精通QSS/自定义控件，熟悉多线程通信。\n薪资：12k-25k";
        } else if(field.contains("硬件")) {
            hrInfo = "🔥 招聘中：硬件研发工程师 / PCB设计\n要求：精通Allegro/Altium，熟悉ARM架构。\n薪资：18k-35k";
        } else if(field.contains("底层开发")) {
            hrInfo = "🔥 招聘中：BSP固件工程师\n要求：精通U-Boot/Kernel移植，熟悉各种总线协议。\n薪资：20k+";
        }

        QMessageBox *box = new QMessageBox(this);
        box->setWindowTitle("🔍 小而美公司深度背调: " + company);
        box->setText(QString("<b>1. 技术护城河 (爱企查-知识产权):</b><br>"
                             "• 核心方向: %1<br>"
                             "• 深度建议: 重点查看其[发明专利]数量。专利多的公司技术壁垒高，适合开发者长期成长。<br><br>"
                             "<b>2. 经营稳健度 (爱企查-年报):</b><br>"
                             "• 发展评测: 专精特新认证企业<br>"
                             "• 避坑建议: 在爱企查查看[社保人数]趋势。稳健增长的中小型公司(50-200人)是理想的“小而美”。<br><br>"
                             "<b>3. 投递方案建议:</b><br>"
                             "• 实时在招岗位 (点击下方链接查看):<br>"
                             "• 实时背调操作: 建议优先点击[爱企查-专利/年报], 查看[股权穿透图]判定是否为大厂全资控股的「小而美」。搜索其【技术总监/主管】，投递作品集往往比盲投HR更有效。")
                     .arg(field).arg(hrInfo));
        box->setIcon(QMessageBox::Information);
        box->addButton("爱企查查年报/专利", QMessageBox::ActionRole);
        box->addButton("BOSS直聘找主管", QMessageBox::ActionRole);
        box->addButton("智联招聘找人", QMessageBox::ActionRole);
        box->addButton("关闭", QMessageBox::RejectRole);
        
        int res = box->exec();
        if(res == 0) QDesktopServices::openUrl(QUrl(QString("https://aiqicha.baidu.com/s?q=%1").arg(company)));
        else if(res == 1) QDesktopServices::openUrl(QUrl(QString("https://www.zhipin.com/web/geek/job?query=%1").arg(company)));
        else if(res == 2) QDesktopServices::openUrl(QUrl(QString("https://sou.zhaopin.com/?jl=801&kw=%1").arg(company)));
        delete box;
    });

    connect(workTable, &QTableWidget::customContextMenuRequested, [this](const QPoint &pos){
        QTableWidgetItem *item = workTable->itemAt(pos);
        if(!item) return;
        QMenu menu;
        QAction *copyAction = menu.addAction("📋 复制内容");
        connect(copyAction, &QAction::triggered, [item](){
            QApplication::clipboard()->setText(item->text());
        });
        menu.exec(workTable->viewport()->mapToGlobal(pos));
    });
    workPageLayout->addWidget(workTable);

    auto performWorkQuery = [this](){
        QString districtFilter = provinceCombo->currentText();
        QString keyword = companySearchEdit->text().trimmed();

        workTable->setRowCount(0);
        
        struct Firm { QString name; QString loc; QString batch; QString score; QString field; };
        QList<Firm> firms = {
            {"零八一电子集团四川力源电子有限公司", "高新区", "第七批", "⭐⭐⭐⭐⭐", "嵌入式硬件/军工"},
            {"四川思创激光科技有限公司", "武侯区", "第七批", "⭐⭐⭐⭐", "激光控制/嵌入式软件"},
            {"成都普什信息自动化有限公司", "高新区", "第七批", "⭐⭐⭐⭐⭐", "QT上位机/自动化"},
            {"成都中科卓尔智能科技集团有限公司", "双流区", "第七批", "⭐⭐⭐", "智能制造/软件"},
            {"四川易诚智讯科技有限公司", "成都其他", "第七批", "⭐⭐⭐", "物联网/嵌入式"},
            {"四川中科朗星光电科技有限公司", "双流区", "第七批", "⭐⭐⭐⭐", "光电/嵌入式硬件"},
            {"成都赛英科技有限公司", "成都其他", "第七批", "⭐⭐⭐⭐⭐", "雷达/嵌入式系统"},
            {"成都中科微信息技术研究院有限公司", "高新区", "第七批", "⭐⭐⭐⭐⭐", "芯片设计/底层开发"},
            {"成都易瞳科技有限公司", "高新区", "第七批", "⭐⭐⭐⭐", "视觉算法/QT驱动"},
            {"成都睿沿科技有限公司", "成都其他", "第七批", "⭐⭐⭐", "AI/嵌入式软件"},
            {"四川安迪科技实业有限公司", "武侯区", "第七批", "⭐⭐⭐⭐", "射频/硬件设计"},
            {"成都市易冲半导体有限公司", "高新区", "第七批", "⭐⭐⭐⭐⭐", "电源管理/硬件"},
            {"零八一电子集团四川力源电子有限公司", "高新区", "第七批", "⭐⭐⭐⭐⭐", "嵌入式硬件/军工"},
            {"四川思创激光科技有限公司", "武侯区", "第七批", "⭐⭐⭐⭐", "激光控制/嵌入式软件"},
            {"成都普什信息自动化有限公司", "高新区", "第七批", "⭐⭐⭐⭐⭐", "QT上位机/自动化"},
            {"成都中科卓尔智能科技集团有限公司", "双流区", "第七批", "⭐⭐⭐", "智能制造/软件"},
            {"四川易诚智讯科技有限公司", "成都其他", "第七批", "⭐⭐⭐", "物联网/嵌入式"},
            {"四川中科朗星光电科技有限公司", "双流区", "第七批", "⭐⭐⭐⭐", "光电/嵌入式硬件"},
            {"成都赛英科技有限公司", "成都其他", "第七批", "⭐⭐⭐⭐⭐", "雷达/嵌入式系统"},
            {"成都中科微信息技术研究院有限公司", "高新区", "第七批", "⭐⭐⭐⭐⭐", "芯片设计/底层开发"},
            {"成都易瞳科技有限公司", "高新区", "第七批", "⭐⭐⭐⭐", "视觉算法/QT驱动"},
            {"成都睿沿科技有限公司", "成都其他", "第七批", "⭐⭐⭐", "AI/嵌入式软件"},
            {"四川安迪科技实业有限公司", "武侯区", "第七批", "⭐⭐⭐⭐", "射频/硬件设计"},
            {"成都市易冲半导体有限公司", "高新区", "第七批", "⭐⭐⭐⭐⭐", "电源管理/硬件"},
            {"成都虚谷伟业科技有限公司", "高新区", "第七批", "⭐⭐⭐", "数据库/后端"},
            {"佳缘科技股份有限公司", "高新区", "第七批", "⭐⭐⭐⭐", "网络安全/嵌入式"},
            {"英诺达（成都）电子科技有限公司", "高新区", "第七批", "⭐⭐⭐⭐", "EDA/QT开发"},
            {"德能森智能科技（成都）有限公司", "天府新区", "第七批", "⭐⭐⭐⭐⭐", "智能家居/QT上位机"},
            {"四川锦江电子医疗器械科技股份有限公司", "武侯区", "第七批", "⭐⭐⭐⭐⭐", "医疗器械/嵌入式软件"},
            {"成都華興匯明科技有限公司", "高新区", "第七批", "⭐⭐⭐⭐", "航空电子/硬件"},
            {"四川荣创新能动力系统有限公司", "成都其他", "第七批", "⭐⭐⭐⭐", "氢能控制/嵌入式"},
            {"成都川缆电缆有限公司", "成都其他", "新第四批", "⭐", "电缆制造"},
            {"成都工具研究所有限公司", "成都其他", "新第四批", "⭐⭐⭐", "精密刀具/制造"},
            {"成都光明光学元件有限公司", "成都其他", "新第四批", "⭐⭐⭐⭐", "光学玻璃/精密仪器"},
            {"成都玖锦科技有限公司", "高新区", "新第四批", "⭐⭐⭐⭐⭐", "电子测量/嵌入式硬件"},
            {"成都盟升电子技术股份有限公司", "高新区", "新第四批", "⭐⭐⭐⭐⭐", "卫星导航/嵌入式软件"},
            {"成都南方电子仪表有限公司", "成都其他", "新第四批", "⭐⭐⭐", "智能仪表/嵌入式"},
            {"成都瑞雪丰泰精密电子股份有限公司", "高新区", "新第四批", "⭐⭐⭐⭐", "微波组件/硬件"},
            {"成都新航工业科技股份有限公司", "双流区", "新第四批", "⭐⭐⭐⭐", "航空电子/嵌入式"},
            {"四川华控图形科技有限公司", "高新区", "新第四批", "⭐⭐⭐⭐⭐", "图形渲染/QT上位机"},
            {"中电九天智能科技有限公司", "高新区", "新第四批", "⭐⭐⭐⭐", "工业软件/MES"},
            {"成都雷电微力科技股份有限公司", "高新区", "新第四批", "⭐⭐⭐⭐⭐", "微波集成/硬件设计"},
            {"成都瑞迪威科技有限公司", "高新区", "新第四批", "⭐⭐⭐⭐", "毫米波芯片/嵌入式"},
            {"成都菲斯洛克电子技术有限公司", "高新区", "新第四批", "⭐⭐⭐⭐", "频率源/底层开发"},
            {"成都宜泊信息科技有限公司", "高新区", "新第四批", "⭐⭐⭐⭐", "智慧泊车/QT+云端"},
            {"成都华光瑞芯微电子股份有限公司", "高新区", "新第四批", "⭐⭐⭐⭐⭐", "模拟集成电路/硬件"},
            {"成都仕芯半导体有限公司", "高新区", "新第四批", "⭐⭐⭐⭐⭐", "微波半导体/芯片设计"},
            {"成都新西旺自动化科技有限公司", "双流区", "新第四批", "⭐⭐⭐⭐", "视觉检测/QT界面"},
            {"四川观想科技股份有限公司", "天府新区", "新第四批", "⭐⭐⭐⭐⭐", "装备信息化/嵌入式软件"},
            {"四川赛狄信息技术股份公司", "高新区", "新第四批", "⭐⭐⭐⭐", "数据采集/嵌入式"},
            {"成都泰盟软件有限公司", "成都其他", "新第四批", "⭐⭐⭐⭐", "医学仪器/QT上位机"},
            {"成都优博创通信技术有限公司", "高新区", "新第四批", "⭐⭐⭐⭐", "光收发模块/嵌入式"},
            {"成都振芯科技股份有限公司", "高新区", "新第四批", "⭐⭐⭐⭐⭐", "北斗终端/嵌入式+QT"},
            {"中材科技（成都）有限公司", "新津区", "新第四批", "⭐⭐⭐", "压力容器/控制系统"}
        };

        for(const auto &f : firms) {
            if(!districtFilter.isEmpty() && districtFilter != "全部" && !f.loc.contains(districtFilter)) continue;
            if(!keyword.isEmpty() && !f.name.contains(keyword) && !f.field.contains(keyword)) continue;
            
            int r = workTable->rowCount();
            workTable->insertRow(r);
            
            QString techMoat = "高";
            if(f.field.contains("医疗") || f.field.contains("光学")) techMoat = "极高 (专利墙)";
            else if(f.field.contains("集成") || f.field.contains("半导体")) techMoat = "极高 (芯片技术)";
            
            QString stability = "⭐⭐⭐⭐";
            if(f.batch.contains("第七批")) stability = "⭐⭐⭐⭐⭐ (极稳)";

            workTable->setItem(r, 0, new QTableWidgetItem(f.name));
            workTable->setItem(r, 1, new QTableWidgetItem(f.loc));
            workTable->setItem(r, 2, new QTableWidgetItem(techMoat));
            workTable->setItem(r, 3, new QTableWidgetItem(stability));
            workTable->setItem(r, 4, new QTableWidgetItem(f.field));
            
            QTableWidgetItem *actionItem = new QTableWidgetItem("🔍 深度背调");
            actionItem->setTextAlignment(Qt::AlignCenter);
            actionItem->setForeground(Qt::blue);
            workTable->setItem(r, 5, actionItem);
        }
    };
    connect(workQueryBtn, &QPushButton::clicked, performWorkQuery);
    connect(companySearchEdit, &QLineEdit::returnPressed, performWorkQuery);
    QTimer::singleShot(50, workQueryBtn, &QPushButton::click);

    // --- 页面 2: 电脑合理使用助手 ---
    QWidget *toolPage = new QWidget();
    QVBoxLayout *toolPageLayout = new QVBoxLayout(toolPage);
    stackedWidget->addWidget(toolPage);

    usageTracker = new UsageTracker(this);
    usageTracker->load();
    restOverlay = new RestOverlay(); // 独立顶层窗口，不设父对象以免被主窗口裁剪
    toast = new ReminderToast();
    connect(restOverlay, &RestOverlay::postponeRequested, this, &LifeAssistantWidget::onRestPostpone);
    connect(restOverlay, &RestOverlay::restFinished, this, &LifeAssistantWidget::onRestFinished);
    connect(toast, &ReminderToast::finished, this, &LifeAssistantWidget::onToastFinished);

    // 顶部：实时状态 & 捕获
    QGroupBox *topGroup = new QGroupBox("实时状态与程序捕获");
    QVBoxLayout *topV = new QVBoxLayout(topGroup);
    QHBoxLayout *topH = new QHBoxLayout();
    focusInfoLabel = new QLabel("窗口: 正在检测...");
    processNameLabel = new QLabel("进程: 正在检测...");
    pickBtn = new QPushButton("捕获当前程序 (5s)");
    pickBtn->setStyleSheet("background-color: #007aff; color: white; border: 1px solid #007aff; border-radius: 8px; font-weight: 600;");
    topH->addWidget(focusInfoLabel, 2);
    topH->addWidget(processNameLabel, 1);
    topH->addWidget(pickBtn, 1);
    topV->addLayout(topH);
    usageSummaryLabel = new QLabel("连续使用 0分 · 今日屏幕 0分 · 状态：活跃");
    usageSummaryLabel->setStyleSheet("color: #3a3a3c; font-weight: 600;");
    topV->addWidget(usageSummaryLabel);
    toolPageLayout->addWidget(topGroup);

    featureTabs = new QTabWidget();
    toolPageLayout->addWidget(featureTabs, 1);

    // ===== 标签页 1：屏蔽与管控 =====
    QWidget *guardTab = new QWidget();
    QVBoxLayout *guardLayout = new QVBoxLayout(guardTab);
    guardLayout->setContentsMargins(4, 8, 4, 4);
    QTabWidget *guardTabs = new QTabWidget();

    // 子页 1-1：屏蔽规则
    QWidget *ruleTab = new QWidget();
    QVBoxLayout *ruleV = new QVBoxLayout(ruleTab);
    QLabel *ruleHint = new QLabel("右键列表可新增 / 编辑 / 删除规则；顶部「捕获当前程序」会把程序同步到所有规则组。");
    ruleHint->setStyleSheet("color: #6e6e73;");
    ruleV->addWidget(ruleHint);
    ruleListWidget = new QListWidget();
    ruleV->addWidget(ruleListWidget, 1);
    guardTabs->addTab(ruleTab, "🛡 屏蔽规则");
    ruleListWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ruleListWidget, &QListWidget::customContextMenuRequested, this, &LifeAssistantWidget::showRuleContextMenu);

    // 子页 1-2：定时关机与离开关机
    QWidget *shutdownTab = new QWidget();
    QVBoxLayout *shutdownV = new QVBoxLayout(shutdownTab);

    QGroupBox *taskGroup = new QGroupBox("🕒 定时关机任务（右键表格新增 / 编辑 / 删除）");
    QVBoxLayout *taskV = new QVBoxLayout(taskGroup);
    taskTable = new QTableWidget(0, 4);
    taskTable->setHorizontalHeaderLabels({"启用", "时间", "类型", "删除"});
    taskTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    taskTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    taskV->addWidget(taskTable);
    shutdownV->addWidget(taskGroup, 1);
    taskTable->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(taskTable, &QTableWidget::customContextMenuRequested, this, &LifeAssistantWidget::showTaskContextMenu);

    QGroupBox *idleGroup = new QGroupBox("🌙 窗口离开前台则关机");
    QVBoxLayout *idleV = new QVBoxLayout(idleGroup);
    QHBoxLayout *idleH = new QHBoxLayout();
    idleEnableCheck = new QCheckBox("启用");
    idleStartEdit = new QTimeEdit(QTime(23, 0));
    idleStartEdit->setDisplayFormat("HH:mm");
    idleProcEdit = new QLineEdit();
    idleProcEdit->setPlaceholderText("监控窗口标题，可捕获填入");
    idleDelaySpin = new QSpinBox();
    idleDelaySpin->setRange(1, 600);
    idleDelaySpin->setValue(60);
    idleDelaySpin->setSuffix("秒");
    idleH->addWidget(idleEnableCheck);
    idleH->addWidget(new QLabel("开始"));
    idleH->addWidget(idleStartEdit);
    idleH->addWidget(idleProcEdit, 1);
    idleH->addWidget(new QLabel("倒计时"));
    idleH->addWidget(idleDelaySpin);
    idleV->addLayout(idleH);
    idleStatusLabel = new QLabel("未启用");
    idleV->addWidget(idleStatusLabel);
    shutdownV->addWidget(idleGroup);
    guardTabs->addTab(shutdownTab, "🕒 定时与离开关机");

    // 子页 1-3：时长限额与夜间管控
    QWidget *limitTab = new QWidget();
    QVBoxLayout *limitV = new QVBoxLayout(limitTab);

    QGroupBox *dailyGroup = new QGroupBox("⏰ 每日屏幕总时长上限");
    QHBoxLayout *dailyH = new QHBoxLayout(dailyGroup);
    dailyLimitCheck = new QCheckBox("启用上限");
    dailyLimitSpin = new QSpinBox();
    dailyLimitSpin->setRange(30, 1440);
    dailyLimitSpin->setValue(480);
    dailyLimitSpin->setSuffix(" 分钟/天");
    QLabel *dailyHint = new QLabel("达到上限后弹出全屏遮罩，只能休息或有限次推迟 5 分钟");
    dailyHint->setStyleSheet("color: #6e6e73;");
    dailyH->addWidget(dailyLimitCheck);
    dailyH->addWidget(dailyLimitSpin);
    dailyH->addWidget(dailyHint, 1);
    limitV->addWidget(dailyGroup);

    QGroupBox *nightGroup = new QGroupBox("🌙 夜间休息时段");
    QHBoxLayout *nightH = new QHBoxLayout(nightGroup);
    nightCheck = new QCheckBox("启用夜间管控");
    nightStartEdit = new QTimeEdit(QTime(22, 30));
    nightStartEdit->setDisplayFormat("HH:mm");
    nightEndEdit = new QTimeEdit(QTime(6, 30));
    nightEndEdit->setDisplayFormat("HH:mm");
    QLabel *nightHint = new QLabel("时段内（支持跨零点）弹出全屏遮罩，阻止继续使用电脑");
    nightHint->setStyleSheet("color: #6e6e73;");
    nightH->addWidget(nightCheck);
    nightH->addWidget(new QLabel("从"));
    nightH->addWidget(nightStartEdit);
    nightH->addWidget(new QLabel("到"));
    nightH->addWidget(nightEndEdit);
    nightH->addWidget(nightHint, 1);
    limitV->addWidget(nightGroup);

    QGroupBox *appLimitGroup = new QGroupBox("📱 单应用每日限额（达到上限后自动最小化 / 关闭）");
    QVBoxLayout *appLimitV = new QVBoxLayout(appLimitGroup);
    appLimitTable = new QTableWidget(0, 4);
    appLimitTable->setHorizontalHeaderLabels({"程序关键字（如 chrome、steam.exe）", "每日上限(分钟)", "启用", "操作"});
    appLimitTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    appLimitTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    appLimitTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    appLimitTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    appLimitTable->verticalHeader()->setVisible(false);
    appLimitTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    appLimitTable->setMinimumHeight(110);
    appLimitV->addWidget(appLimitTable, 1);
    QHBoxLayout *appLimitBtns = new QHBoxLayout();
    QPushButton *addAppLimitBtn = new QPushButton("➕ 添加应用限额");
    QPushButton *delAppLimitBtn = new QPushButton("➖ 删除选中");
    appLimitBtns->addWidget(addAppLimitBtn);
    appLimitBtns->addWidget(delAppLimitBtn);
    appLimitBtns->addStretch(1);
    appLimitV->addLayout(appLimitBtns);
    limitV->addWidget(appLimitGroup, 1);

    QGroupBox *policyGroup = new QGroupBox("⚙ 管控策略");
    QHBoxLayout *policyH = new QHBoxLayout(policyGroup);
    limitPostponeSpin = new QSpinBox();
    limitPostponeSpin->setRange(0, 10);
    limitPostponeSpin->setValue(3);
    limitPostponeSpin->setSuffix(" 次");
    QLabel *policyHint = new QLabel("每次推迟 5 分钟；次数用完后遮罩无法关闭，直到时段结束或次日零点");
    policyHint->setStyleSheet("color: #6e6e73;");
    policyH->addWidget(new QLabel("每项管控每天最多可推迟"));
    policyH->addWidget(limitPostponeSpin);
    policyH->addWidget(policyHint, 1);
    limitV->addWidget(policyGroup);

    guardTabs->addTab(limitTab, "⏰ 时长与夜间管控");

    QSplitter *guardSplitter = new QSplitter(Qt::Horizontal);
    guardSplitter->addWidget(guardTabs);
    QGroupBox *calGroup = new QGroupBox("节假日助手");
    QVBoxLayout *calV = new QVBoxLayout(calGroup);
    calendar = new QCalendarWidget();
    calendar->setGridVisible(true);
    calV->addWidget(calendar);
    guardSplitter->addWidget(calGroup);
    guardSplitter->setStretchFactor(0, 3);
    guardSplitter->setStretchFactor(1, 2);
    guardLayout->addWidget(guardSplitter, 1);

    featureTabs->addTab(guardTab, "🛡 屏蔽与管控");

    // ===== 标签页 2：使用统计 =====
    statsTabPage = new QWidget();
    QVBoxLayout *statsV = new QVBoxLayout(statsTabPage);

    QSplitter *statsSplit = new QSplitter(Qt::Horizontal);
    QGroupBox *todayGroup = new QGroupBox("📅 今日概览");
    QVBoxLayout *todayV = new QVBoxLayout(todayGroup);
    todayTotalLabel = new QLabel("今日屏幕时长：0分");
    todayTotalLabel->setTextFormat(Qt::RichText);
    todayContinuousLabel = new QLabel("连续使用：0分");
    todayContinuousLabel->setStyleSheet("color: #3a3a3c;");
    todayV->addWidget(todayTotalLabel);
    todayV->addWidget(todayContinuousLabel);
    appStatTable = new QTableWidget(0, 3);
    appStatTable->setHorizontalHeaderLabels({"程序", "使用时长", "占比"});
    appStatTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    appStatTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    appStatTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    appStatTable->verticalHeader()->setVisible(false);
    appStatTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    appStatTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    appStatTable->setAlternatingRowColors(true);
    todayV->addWidget(appStatTable, 1);
    statsSplit->addWidget(todayGroup);

    QWidget *chartHost = new QWidget();
    QVBoxLayout *chartV = new QVBoxLayout(chartHost);
    chartV->setContentsMargins(0, 0, 0, 0);
    weekChart = new UsageBarChart();
    weekChart->setTitle("近 7 天每日使用");
    hourChart = new UsageBarChart();
    hourChart->setTitle("今日分时使用");
    chartV->addWidget(weekChart, 1);
    chartV->addWidget(hourChart, 1);
    statsSplit->addWidget(chartHost);
    statsSplit->setStretchFactor(0, 2);
    statsSplit->setStretchFactor(1, 3);
    statsV->addWidget(statsSplit, 1);

    QHBoxLayout *statsBtns = new QHBoxLayout();
    QPushButton *statsRefreshBtn = new QPushButton("🔄 刷新统计");
    QPushButton *statsExportBtn = new QPushButton("📤 导出近7天 CSV");
    QPushButton *clearTodayBtn = new QPushButton("🧹 清空今日统计");
    statsBtns->addWidget(statsRefreshBtn);
    statsBtns->addWidget(statsExportBtn);
    statsBtns->addWidget(clearTodayBtn);
    statsBtns->addStretch(1);
    statsV->addLayout(statsBtns);

    featureTabs->addTab(statsTabPage, "📊 使用统计");

    // ===== 标签页 3：健康提醒 =====
    QWidget *healthTab = new QWidget();
    QVBoxLayout *healthV = new QVBoxLayout(healthTab);

    QGroupBox *fatigueGroup = new QGroupBox("😴 疲劳提醒（全屏强制休息）");
    QVBoxLayout *fatigueV = new QVBoxLayout(fatigueGroup);
    QHBoxLayout *fH = new QHBoxLayout();
    fatigueCheck = new QCheckBox("开启疲劳提醒");
    workSpin = new QSpinBox(); workSpin->setRange(1, 120); workSpin->setValue(40); workSpin->setSuffix(" 分钟专注");
    restSpin = new QSpinBox(); restSpin->setRange(1, 60); restSpin->setValue(10); restSpin->setSuffix(" 分钟休息");
    fH->addWidget(fatigueCheck);
    fH->addWidget(workSpin);
    fH->addWidget(restSpin);
    fH->addStretch(1);
    fatigueV->addLayout(fH);
    QHBoxLayout *fH2 = new QHBoxLayout();
    restOverlayCheck = new QCheckBox("休息时显示全屏遮罩");
    restOverlayCheck->setChecked(true);
    restLockCheck = new QCheckBox("休息时锁定屏幕");
    restPostponeSpin = new QSpinBox(); restPostponeSpin->setRange(0, 5); restPostponeSpin->setValue(2); restPostponeSpin->setSuffix(" 次");
    fH2->addWidget(restOverlayCheck);
    fH2->addWidget(restLockCheck);
    fH2->addWidget(new QLabel("每轮可推迟 5 分钟"));
    fH2->addWidget(restPostponeSpin);
    fH2->addStretch(1);
    fatigueV->addLayout(fH2);
    QLabel *fatigueHint = new QLabel("连续使用达到专注时长后进入全屏休息，倒计时结束才能继续使用；关闭「全屏遮罩」则改为轻提示并重新计时。");
    fatigueHint->setWordWrap(true);
    fatigueHint->setStyleSheet("color: #6e6e73;");
    fatigueV->addWidget(fatigueHint);
    healthV->addWidget(fatigueGroup);

    QGroupBox *lightGroup = new QGroupBox("👀 护眼与健康提醒（右上角轻提示，不打断操作）");
    QGridLayout *lightGrid = new QGridLayout(lightGroup);
    eyeCheck = new QCheckBox("20-20-20 护眼提醒");
    eyeIntervalSpin = new QSpinBox(); eyeIntervalSpin->setRange(5, 120); eyeIntervalSpin->setValue(20); eyeIntervalSpin->setSuffix(" 分钟一次");
    eyeDurationSpin = new QSpinBox(); eyeDurationSpin->setRange(5, 120); eyeDurationSpin->setValue(20); eyeDurationSpin->setSuffix(" 秒远眺");
    stretchCheck = new QCheckBox("久坐拉伸提醒");
    stretchIntervalSpin = new QSpinBox(); stretchIntervalSpin->setRange(15, 180); stretchIntervalSpin->setValue(45); stretchIntervalSpin->setSuffix(" 分钟一次");
    waterCheck = new QCheckBox("喝水提醒");
    waterIntervalSpin = new QSpinBox(); waterIntervalSpin->setRange(15, 240); waterIntervalSpin->setValue(60); waterIntervalSpin->setSuffix(" 分钟一次");
    lightGrid->addWidget(eyeCheck, 0, 0);
    lightGrid->addWidget(eyeIntervalSpin, 0, 1);
    lightGrid->addWidget(eyeDurationSpin, 0, 2);
    lightGrid->addWidget(stretchCheck, 1, 0);
    lightGrid->addWidget(stretchIntervalSpin, 1, 1);
    lightGrid->addWidget(waterCheck, 2, 0);
    lightGrid->addWidget(waterIntervalSpin, 2, 1);
    lightGrid->setColumnStretch(3, 1);
    healthV->addWidget(lightGroup);

    QGroupBox *idleJudgeGroup = new QGroupBox("🚶 离开判定");
    QHBoxLayout *judgeH = new QHBoxLayout(idleJudgeGroup);
    idleThresholdSpin = new QSpinBox();
    idleThresholdSpin->setRange(1, 30);
    idleThresholdSpin->setValue(1);
    idleThresholdSpin->setSuffix(" 分钟");
    QLabel *judgeHint = new QLabel("无键盘鼠标操作超过该时长视为离开：不计入使用时长，连续使用计时清零，健康提醒暂停。");
    judgeHint->setWordWrap(true);
    judgeHint->setStyleSheet("color: #6e6e73;");
    judgeH->addWidget(new QLabel("超过"));
    judgeH->addWidget(idleThresholdSpin);
    judgeH->addWidget(judgeHint, 1);
    healthV->addWidget(idleJudgeGroup);
    healthV->addStretch(1);

    featureTabs->addTab(healthTab, "🧘 健康提醒");

    // 底部控制
    QHBoxLayout *bottom = new QHBoxLayout();
    workDayLabel = new QLabel("节假日状态同步中...");
    QPushButton *saveBtn = new QPushButton("✅ 保存所有设置并生效");
    saveBtn->setFixedHeight(42);
    saveBtn->setMinimumWidth(240);
    saveBtn->setStyleSheet("background-color: #007aff; color: white; border: 1px solid #007aff; border-radius: 8px; font-weight: 600;");
    bottom->addWidget(workDayLabel, 1);
    bottom->addWidget(saveBtn);
    toolPageLayout->addLayout(bottom);

    // --- 页面 3: 待办便签（仿 PaperTodo 的桌面胶囊待办） ---
    todoBoard = new TodoBoard(this);
    todoPage = new TodoPageWidget(todoBoard);
    stackedWidget->addWidget(todoPage);

    // 定时器初始化
    // 焦点检测常驻运行：即使切到其他页面或最小化到托盘，屏蔽规则、疲劳提醒与使用统计依然生效
    focusTimer = new QTimer(this);
    connect(focusTimer, &QTimer::timeout, this, &LifeAssistantWidget::updateFocusWindow);
    focusTimer->start(1000);

    focusTimeoutTimer = new QTimer(this);
    focusTimeoutTimer->setSingleShot(true);
    focusTimeoutTimer->setInterval(500);
    connect(focusTimeoutTimer, &QTimer::timeout, this, &LifeAssistantWidget::onFocusProcessTimeout);

    focusProcess = new QProcess(this);
    connect(focusProcess,
            static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished),
            this,
            &LifeAssistantWidget::onFocusProcessFinished);

    checkTimer = new QTimer(this);
    connect(checkTimer, &QTimer::timeout, this, &LifeAssistantWidget::checkTasks);
    connect(checkTimer, &QTimer::timeout, this, &LifeAssistantWidget::checkIdleShutdown);
    connect(checkTimer, &QTimer::timeout, this, &LifeAssistantWidget::onSecondTick);
    checkTimer->start(1000);

    // 信号绑定
    connect(pickBtn, &QPushButton::clicked, this, &LifeAssistantWidget::startPickWindow);
    connect(saveBtn, &QPushButton::clicked, this, &LifeAssistantWidget::saveSettings);
    connect(fatigueCheck, &QCheckBox::toggled, this, &LifeAssistantWidget::toggleFatigue);
    connect(idleEnableCheck, &QCheckBox::toggled, this, &LifeAssistantWidget::onIdleShutdownToggled);
    connect(addAppLimitBtn, &QPushButton::clicked, this, [this]() { addAppLimitRow(); });
    connect(delAppLimitBtn, &QPushButton::clicked, this, [this]() {
        const int row = appLimitTable->currentRow();
        if (row >= 0)
            appLimitTable->removeRow(row);
    });
    connect(statsRefreshBtn, &QPushButton::clicked, this, &LifeAssistantWidget::refreshStatsUi);
    connect(statsExportBtn, &QPushButton::clicked, this, &LifeAssistantWidget::exportStatsCsv);
    connect(clearTodayBtn, &QPushButton::clicked, this, &LifeAssistantWidget::clearTodayStats);
    connect(featureTabs, &QTabWidget::currentChanged, this, [this](int) { refreshStatsUi(); });

    loadSettings();
    refreshStatsUi();
    checkWorkDay();
}

void LifeAssistantWidget::onSidebarChanged(int index) {
    stackedWidget->setCurrentIndex(index);
}

LifeAssistantWidget::~LifeAssistantWidget() {
    if (usageTracker)
        usageTracker->save();
    if (restOverlay) {
        restOverlay->stop();
        delete restOverlay;
        restOverlay = nullptr;
    }
    if (toast) {
        delete toast;
        toast = nullptr;
    }
    delete captureWin;
}

bool LifeAssistantWidget::isSelfProcess(const QString &proc) const
{
    if (proc.isEmpty())
        return true;
    const QString lower = proc.toLower();
    if (lower.contains(QStringLiteral("lifeassistant"))
        || lower.contains(QStringLiteral("modbustcpassistant"))) {
        return true;
    }
    const QString selfBase = QFileInfo(QCoreApplication::applicationFilePath()).fileName().toLower();
    return lower == selfBase;
}

void LifeAssistantWidget::toggleFatigue(bool enabled) {
    if (enabled) {
        continuousSeconds = 0;
        fatigueResting = false;
        return;
    }
    if (fatigueResting) {
        fatigueResting = false;
        if (overlayPurpose == OverlayFatigueRest && restOverlay) {
            restOverlay->stop();
            overlayPurpose = OverlayNone;
        }
    }
}

void LifeAssistantWidget::onWatchProcessCaptured(const QString &title)
{
    const QString watched = title.trimmed();
    if (watched.isEmpty()) {
        QMessageBox::warning(this, "提示", "未能设为关机监控窗口。");
        return;
    }
    if (idleProcEdit)
        idleProcEdit->setText(watched);
    QMessageBox::information(this, "已设置",
        QString("窗口 [%1] 已设为关机监控窗口。").arg(watched));
}

void LifeAssistantWidget::onIdleShutdownToggled(bool enabled)
{
    if (enabled) {
        checkIdleShutdown();
        return;
    }
    if (countdownActive)
        abortShutdown();
    setIdleArmed(false);
    updateIdleStatusLabel(QStringLiteral("未启用"));
}

void LifeAssistantWidget::onProcessCaptured(const QString &proc) {
    if (rules.isEmpty()) {
        QMessageBox::warning(this, "提示", "请创建一个规则组！");
        return;
    }

    bool addedAny = false;
    for (auto &rule : rules) {
        bool exists = false;
        for (const auto &e : rule.entrySofts)
            if (e.text == proc) { exists = true; break; }

        if (!exists) {
            ShieldRule::RuleEntry e;
            e.text = proc;
            e.enabled = false;
            rule.entrySofts.append(e);
            addedAny = true;
        }
    }

    if (addedAny) {
        QMessageBox::information(this, "捕获成功",
            QString("程序 [%1] 已同步到所有规则组。\n请编辑规则勾选 [启用] 以生效。").arg(proc));
        saveSettings();
    } else {
        QMessageBox::information(this, "提示", "该程序已在所有规则组中。");
    }
}

void LifeAssistantWidget::addShieldRule() {
    RuleDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted) {
        rules.append(dlg.getRule());
        updateRuleListUI();
        saveSettings();
    }
}

void LifeAssistantWidget::editShieldRule() {
    int idx = ruleListWidget->currentRow();
    if (idx < 0) return;

    RuleDialog dlg(this);
    dlg.setRule(rules[idx]);
    if (dlg.exec() == QDialog::Accepted) {
        rules[idx] = dlg.getRule();
        updateRuleListUI();
        saveSettings();
    }
}

void LifeAssistantWidget::removeShieldRule() {
    int idx = ruleListWidget->currentRow();
    if (idx < 0) return;
    if (QMessageBox::question(this, "确认", "确定要删除该规则组吗？") == QMessageBox::Yes) {
        rules.removeAt(idx);
        updateRuleListUI();
        saveSettings();
    }
}

void LifeAssistantWidget::showRuleContextMenu(const QPoint &pos) {
    QMenu menu(this);
    QAction *addAct = menu.addAction("新增规则");
    QAction *editAct = menu.addAction("编辑规则");
    QAction *delAct = menu.addAction("删除规则");

    QListWidgetItem *item = ruleListWidget->itemAt(pos);
    if (!item) {
        editAct->setEnabled(false);
        delAct->setEnabled(false);
    }

    connect(addAct, &QAction::triggered, this, &LifeAssistantWidget::addShieldRule);
    connect(editAct, &QAction::triggered, this, &LifeAssistantWidget::editShieldRule);
    connect(delAct, &QAction::triggered, this, &LifeAssistantWidget::removeShieldRule);

    menu.exec(ruleListWidget->mapToGlobal(pos));
}

void LifeAssistantWidget::showTaskContextMenu(const QPoint &pos) {
    QMenu menu(this);
    QAction *addAct = menu.addAction("新增关机任务");
    QAction *editAct = menu.addAction("编辑时间/类型");
    QAction *delAct = menu.addAction("删除任务");

    QTableWidgetItem *item = taskTable->itemAt(pos);
    int row = item ? item->row() : -1;
    if (row < 0) {
        editAct->setEnabled(false);
        delAct->setEnabled(false);
    }

    connect(addAct, &QAction::triggered, this, &LifeAssistantWidget::addTask);
    connect(editAct, &QAction::triggered, this, [this, row]() { editTaskAt(row); });
    connect(delAct, &QAction::triggered, this, [this, row]() {
        if (row >= 0) taskTable->removeRow(row);
    });

    menu.exec(taskTable->mapToGlobal(pos));
}

void LifeAssistantWidget::editTaskAt(int row) {
    if (row < 0) return;
    QTimeEdit *te = qobject_cast<QTimeEdit *>(taskTable->cellWidget(row, 1));
    if (te) te->setFocus();
}

void LifeAssistantWidget::updateRuleListUI() {
    ruleListWidget->clear();
    for (const auto &r : rules) {
        QListWidgetItem *item = new QListWidgetItem(r.name);
        if (!r.enabled) item->setForeground(Qt::gray);
        ruleListWidget->addItem(item);
    }
}

void LifeAssistantWidget::saveSettings() {
    QSettings s("MyCompany", "LifeAssistant");

    QJsonArray rArr;
    for (const auto &rule : rules) {
        QJsonObject rObj;
        rObj["name"] = rule.name;
        rObj["idx"] = rule.index;
        rObj["isWhite"] = rule.isWhiteList;
        rObj["rem"] = rule.remark;
        rObj["star"] = rule.starLevel;
        rObj["date"] = rule.createDate;
        rObj["en"] = rule.enabled;

        QJsonArray tsArr;
        for (const auto &ts : rule.timeSlots) {
            QJsonObject tsObj;
            tsObj["type"] = ts.type;
            tsObj["s"] = ts.start.toString("HH:mm");
            tsObj["n"] = ts.end.toString("HH:mm");
            tsArr.append(tsObj);
        }
        rObj["slots"] = tsArr;

        auto saveHelper = [](const QList<ShieldRule::RuleEntry> &list) {
            QJsonArray arr;
            for (const auto &e : list) {
                QJsonObject o;
                o["t"] = e.text;
                o["e"] = e.enabled;
                arr.append(o);
            }
            return arr;
        };
        rObj["titles_v5"] = saveHelper(rule.entryTitles);
        rObj["webs_v5"] = saveHelper(rule.entryWebs);
        rObj["softs_v5"] = saveHelper(rule.entrySofts);
        rObj["apps_v5"] = saveHelper(rule.entryApps);
        rObj["comms_v5"] = saveHelper(rule.entryComms);
        rArr.append(rObj);
    }
    s.setValue("rules_v5", QJsonDocument(rArr).toJson());

    QJsonArray sArr;
    for (int i = 0; i < taskTable->rowCount(); ++i) {
        QJsonObject o;
        o["e"] = taskTable->cellWidget(i, 0)->findChild<QCheckBox *>()->isChecked();
        o["t"] = qobject_cast<QTimeEdit *>(taskTable->cellWidget(i, 1))->time().toString("HH:mm");
        o["y"] = qobject_cast<QComboBox *>(taskTable->cellWidget(i, 2))->currentIndex();
        sArr.append(o);
    }
    s.setValue("st_v2", QJsonDocument(sArr).toJson());

    s.setValue("f_en", fatigueCheck->isChecked());
    s.setValue("f_w", workSpin->value());
    s.setValue("f_r", restSpin->value());

    s.setValue("idle_en", idleEnableCheck && idleEnableCheck->isChecked());
    s.setValue("idle_start", idleStartEdit ? idleStartEdit->time().toString("HH:mm") : QStringLiteral("23:00"));
    s.setValue("idle_proc", idleProcEdit ? idleProcEdit->text().trimmed() : QString());
    s.setValue("idle_delay", idleDelaySpin ? idleDelaySpin->value() : 60);

    // 疲劳提醒策略与离开判定
    s.setValue("f_overlay", restOverlayCheck->isChecked());
    s.setValue("f_lock", restLockCheck->isChecked());
    s.setValue("f_postpone", restPostponeSpin->value());
    s.setValue("idle_threshold", idleThresholdSpin->value());

    // 护眼与健康提醒
    s.setValue("eye_en", eyeCheck->isChecked());
    s.setValue("eye_int", eyeIntervalSpin->value());
    s.setValue("eye_dur", eyeDurationSpin->value());
    s.setValue("stretch_en", stretchCheck->isChecked());
    s.setValue("stretch_int", stretchIntervalSpin->value());
    s.setValue("water_en", waterCheck->isChecked());
    s.setValue("water_int", waterIntervalSpin->value());

    // 时长限额与夜间管控
    s.setValue("limit_daily_en", dailyLimitCheck->isChecked());
    s.setValue("limit_daily_min", dailyLimitSpin->value());
    s.setValue("night_en", nightCheck->isChecked());
    s.setValue("night_start", nightStartEdit->time().toString("HH:mm"));
    s.setValue("night_end", nightEndEdit->time().toString("HH:mm"));
    s.setValue("limit_postpone", limitPostponeSpin->value());

    QJsonArray alArr;
    const QList<AppLimit> limits = collectAppLimits();
    for (const AppLimit &al : limits) {
        QJsonObject o;
        o["p"] = al.proc;
        o["m"] = al.minutes;
        o["e"] = al.enabled;
        alArr.append(o);
    }
    s.setValue("app_limits_v1", QJsonDocument(alArr).toJson());

    if (usageTracker)
        usageTracker->save();

    QMessageBox::information(this, "结果", "配置已保存！");
}

void LifeAssistantWidget::loadSettings() {
    QSettings s("MyCompany", "LifeAssistant");

    rules.clear();
    QByteArray data = s.value("rules_v5").toByteArray();
    if (!data.isEmpty()) {
        QJsonArray rArr = QJsonDocument::fromJson(data).array();
        for (auto rv : rArr) {
            QJsonObject o = rv.toObject();
            ShieldRule r;
            r.name = o["name"].toString();
            r.index = o["idx"].toInt();
            r.isWhiteList = o["isWhite"].toBool();
            r.remark = o["rem"].toString();
            r.starLevel = o["star"].toInt();
            r.createDate = o["date"].toString();
            r.enabled = o["en"].toBool(true);

            QJsonArray tsArr = o["slots"].toArray();
            for (auto tsv : tsArr) {
                QJsonObject tsObj = tsv.toObject();
                ShieldRule::TimeSlot ts;
                ts.type = tsObj["type"].toString();
                ts.start = QTime::fromString(tsObj["s"].toString(), "HH:mm");
                ts.end = QTime::fromString(tsObj["n"].toString(), "HH:mm");
                r.timeSlots.append(ts);
            }

            auto loadEntries = [&](const QString &key) {
                QList<ShieldRule::RuleEntry> list;
                QJsonArray arr = o[key].toArray();
                for (auto v : arr) {
                    QJsonObject obj = v.toObject();
                    ShieldRule::RuleEntry e;
                    e.text = obj["t"].toString();
                    e.enabled = obj["e"].toBool();
                    list.append(e);
                }
                return list;
            };
            r.entryTitles = loadEntries("titles_v5");
            r.entryWebs = loadEntries("webs_v5");
            r.entrySofts = loadEntries("softs_v5");
            r.entryApps = loadEntries("apps_v5");
            r.entryComms = loadEntries("comms_v5");
            rules.append(r);
        }
    }
    updateRuleListUI();

    fatigueCheck->setChecked(s.value("f_en", false).toBool());
    workSpin->setValue(s.value("f_w", 40).toInt());
    restSpin->setValue(s.value("f_r", 10).toInt());

    if (idleEnableCheck) {
        QSignalBlocker blocker(idleEnableCheck);
        idleEnableCheck->setChecked(s.value("idle_en", false).toBool());
    }
    if (idleStartEdit) {
        const QTime start = QTime::fromString(s.value("idle_start", "23:00").toString(), "HH:mm");
        idleStartEdit->setTime(start.isValid() ? start : QTime(23, 0));
    }
    if (idleProcEdit)
        idleProcEdit->setText(s.value("idle_proc").toString());
    if (idleDelaySpin)
        idleDelaySpin->setValue(s.value("idle_delay", 60).toInt());
    idleArmed = s.value("idle_armed", false).toBool();
    countdownActive = false;

    QJsonArray sArr = QJsonDocument::fromJson(s.value("st_v2").toByteArray()).array();
    taskTable->setRowCount(0);
    for (auto v : sArr) {
        addTask();
        int r = taskTable->rowCount() - 1;
        QJsonObject o = v.toObject();
        taskTable->cellWidget(r, 0)->findChild<QCheckBox *>()->setChecked(o["e"].toBool());
        qobject_cast<QTimeEdit *>(taskTable->cellWidget(r, 1))->setTime(QTime::fromString(o["t"].toString(), "HH:mm"));
        qobject_cast<QComboBox *>(taskTable->cellWidget(r, 2))->setCurrentIndex(o["y"].toInt());
    }

    // 疲劳提醒策略与离开判定
    restOverlayCheck->setChecked(s.value("f_overlay", true).toBool());
    restLockCheck->setChecked(s.value("f_lock", false).toBool());
    restPostponeSpin->setValue(s.value("f_postpone", 2).toInt());
    idleThresholdSpin->setValue(s.value("idle_threshold", 1).toInt());

    // 护眼与健康提醒
    eyeCheck->setChecked(s.value("eye_en", false).toBool());
    eyeIntervalSpin->setValue(s.value("eye_int", 20).toInt());
    eyeDurationSpin->setValue(s.value("eye_dur", 20).toInt());
    stretchCheck->setChecked(s.value("stretch_en", false).toBool());
    stretchIntervalSpin->setValue(s.value("stretch_int", 45).toInt());
    waterCheck->setChecked(s.value("water_en", false).toBool());
    waterIntervalSpin->setValue(s.value("water_int", 60).toInt());

    // 时长限额与夜间管控
    dailyLimitCheck->setChecked(s.value("limit_daily_en", false).toBool());
    dailyLimitSpin->setValue(s.value("limit_daily_min", 480).toInt());
    nightCheck->setChecked(s.value("night_en", false).toBool());
    const QTime ns = QTime::fromString(s.value("night_start", "22:30").toString(), "HH:mm");
    nightStartEdit->setTime(ns.isValid() ? ns : QTime(22, 30));
    const QTime ne = QTime::fromString(s.value("night_end", "06:30").toString(), "HH:mm");
    nightEndEdit->setTime(ne.isValid() ? ne : QTime(6, 30));
    limitPostponeSpin->setValue(s.value("limit_postpone", 3).toInt());

    appLimitTable->setRowCount(0);
    const QJsonArray alArr = QJsonDocument::fromJson(s.value("app_limits_v1").toByteArray()).array();
    for (const auto &v : alArr) {
        const QJsonObject o = v.toObject();
        addAppLimitRow(o["p"].toString(), o["m"].toInt(60), o["e"].toBool(true));
    }
    limitDay = QDate(); // 下次计时重新初始化当日管控计数

    checkIdleShutdown();
}

bool LifeAssistantWidget::isBrowser(const QString &p) {
    QString s = p.toLower();
    return s.contains("chrome") || s.contains("firefox") || s.contains("edge") || s.contains("brave");
}

void LifeAssistantWidget::closeForegroundApp(const QString &proc) {
    if (isBrowser(proc)) {
#ifdef Q_OS_WIN
        keybd_event(VK_CONTROL, 0, 0, 0);
        keybd_event('W', 0, 0, 0);
        keybd_event('W', 0, KEYEVENTF_KEYUP, 0);
        keybd_event(VK_CONTROL, 0, KEYEVENTF_KEYUP, 0);
#else
        QProcess::execute("xdotool", QStringList() << "key" << "ctrl+w");
#endif
    } else {
#ifdef Q_OS_WIN
        HWND h = GetForegroundWindow();
        if (h) PostMessage(h, WM_SYSCOMMAND, SC_MINIMIZE, 0);
#else
        QProcess::execute("pkill", QStringList() << "-f" << proc);
#endif
    }
}

bool LifeAssistantWidget::executeBlockAction(const QString &title, const QString &proc) {
    if (isSelfProcess(proc)) return false;

    for (const auto &rule : rules) {
        if (!rule.enabled) continue;

        if (checkSingleRule(rule, title, proc)) {
            closeForegroundApp(proc);
            return true;
        }
    }
    return false;
}

bool LifeAssistantWidget::checkSingleRule(const ShieldRule &rule, const QString &title, const QString &proc) {
    bool timeMatch = false;
    QTime now = QTime::currentTime();
    for (const auto &ts : rule.timeSlots) {
        bool tm = (ts.start <= ts.end) ? (now >= ts.start && now <= ts.end)
                                        : (now >= ts.start || now <= ts.end);
        bool dm = (ts.type == "每天")
                  || (ts.type == "工作日" && isCurrentDayWorkday)
                  || (ts.type == "休息日" && !isCurrentDayWorkday);
        if (tm && dm) { timeMatch = true; break; }
    }
    if (!timeMatch) return false;

    auto contains = [&](const QStringList &list, const QString &target) {
        for (const auto &item : list)
            if (target.contains(item, Qt::CaseInsensitive)) return true;
        return false;
    };

    bool hit = contains(rule.enabledTitles(), title)
               || contains(rule.enabledWebs(), title)
               || contains(rule.enabledSoftwares(), proc)
               || contains(rule.enabledApps(), proc)
               || contains(rule.enabledCommTools(), proc);

    return rule.isWhiteList ? !hit : hit;
}

void LifeAssistantWidget::startPickWindow() {
    isPicking = true;
    pickBtn->setText("正在捕获焦点...");
    pickBtn->setEnabled(false);

    QTimer::singleShot(5000, this, [this]() {
        isPicking = false;
        pickBtn->setText("捕获当前程序 (5s)");
        pickBtn->setEnabled(true);

        QString t = getActiveWindowTitle();
        QString p = getActiveWindowProcessName();

        if (!p.isEmpty() && !isSelfProcess(p)) {
            captureWin->updateInfo(t, p);
            captureWin->show();
            captureWin->raise();
            captureWin->activateWindow();
        }
    });
}

void LifeAssistantWidget::updateFocusWindow()
{
    // 不再依赖页面可见性：切到其他页面或最小化到托盘时依然持续监控
#ifdef Q_OS_WIN
    applyFocusSnapshot(getActiveWindowTitle(), getActiveWindowProcessName());
#else
    requestFocusSnapshot();
#endif
}

void LifeAssistantWidget::requestFocusSnapshot()
{
#ifndef Q_OS_WIN
    if (!focusProcess || focusProcess->state() != QProcess::NotRunning) {
        return;
    }
    static const QString script = QStringLiteral(
        "id=$(xprop -root _NET_ACTIVE_WINDOW 2>/dev/null | cut -d ' ' -f 5); "
        "title=$(xprop -id \"$id\" WM_NAME 2>/dev/null | cut -d '\"' -f 2); "
        "pid=$(xprop -id \"$id\" _NET_WM_PID 2>/dev/null | cut -d ' ' -f 3); "
        "proc=; "
        "if [ -n \"$pid\" ] && [ -r \"/proc/$pid/comm\" ]; then proc=$(cat \"/proc/$pid/comm\"); fi; "
        "printf '%s\\n%s\\n' \"$title\" \"$proc\"");
    focusProcess->start(QStringLiteral("sh"), QStringList() << QStringLiteral("-c") << script);
    if (focusTimeoutTimer) {
        focusTimeoutTimer->start();
    }
#else
    Q_UNUSED(this);
#endif
}

void LifeAssistantWidget::onFocusProcessTimeout()
{
    if (focusProcess && focusProcess->state() != QProcess::NotRunning) {
        focusProcess->kill();
    }
}

void LifeAssistantWidget::onFocusProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    Q_UNUSED(exitCode);
    if (focusTimeoutTimer) {
        focusTimeoutTimer->stop();
    }
    if (exitStatus != QProcess::NormalExit || !focusProcess) {
        return;
    }
    const QStringList lines = QString::fromUtf8(focusProcess->readAllStandardOutput())
                                  .split(QLatin1Char('\n'));
    const QString title = lines.value(0).trimmed();
    const QString proc = lines.value(1).trimmed();
    applyFocusSnapshot(title, proc);
}

void LifeAssistantWidget::applyFocusSnapshot(const QString &title, const QString &proc)
{
    const bool unchanged = (title == lastFocusTitle && proc == lastFocusProc);
    lastFocusTitle = title;
    lastFocusProc = proc;

    if (!unchanged) {
        focusInfoLabel->setText(QStringLiteral("窗口: ") + title.left(50));
        processNameLabel->setText(QStringLiteral("进程: ") + proc);
    }

    const bool idle = getIdleSeconds() >= idleThresholdSeconds();
    lastIdleState = idle;
    const bool overlayUp = restOverlay && restOverlay->isActive();

    if (!idle && !overlayUp) {
        QString p = proc.trimmed();
        if (p.isEmpty())
            p = QStringLiteral("未知程序");
        usageTracker->addSecond(p, QDate::currentDate());
        ++continuousSeconds;
        ++eyeSeconds;
        ++stretchSeconds;
        ++waterSeconds;
    } else if (idle) {
        // 离开电脑超过判定时间视为自然休息：连续使用计时清零
        continuousSeconds = 0;
    }

    if (isPicking)
        return;

    if (overlayUp)
        return; // 全屏遮罩已阻断操作，不再叠加屏蔽规则

    if (executeBlockAction(title, proc))
        return;
    enforceAppLimits(proc);
}

void LifeAssistantWidget::addTask() {
    int r = taskTable->rowCount();
    taskTable->insertRow(r);
    QCheckBox *c = new QCheckBox();
    c->setChecked(true);
    QWidget *cnt = new QWidget();
    QHBoxLayout *l = new QHBoxLayout(cnt);
    l->addWidget(c);
    l->setAlignment(Qt::AlignCenter);
    l->setContentsMargins(0, 0, 0, 0);
    taskTable->setCellWidget(r, 0, cnt);
    taskTable->setCellWidget(r, 1, new QTimeEdit(QTime(23, 30)));
    QComboBox *cb = new QComboBox();
    cb->addItems({"每天", "工作日", "休息日"});
    taskTable->setCellWidget(r, 2, cb);
    QPushButton *d = new QPushButton("删除");
    connect(d, &QPushButton::clicked, this, [this, d]() {
        for (int row = 0; row < taskTable->rowCount(); ++row) {
            if (taskTable->cellWidget(row, 3) == d) {
                taskTable->removeRow(row);
                break;
            }
        }
    });
    taskTable->setCellWidget(r, 3, d);
}

void LifeAssistantWidget::checkIdleShutdown()
{
    if (!idleEnableCheck || !idleEnableCheck->isChecked()) {
        if (countdownActive)
            abortShutdown();
        if (idleArmed)
            setIdleArmed(false);
        updateIdleStatusLabel(QStringLiteral("未启用"));
        return;
    }

    const QString watched = idleProcEdit ? idleProcEdit->text().trimmed() : QString();
    if (watched.isEmpty()) {
        if (countdownActive)
            abortShutdown();
        updateIdleStatusLabel(QStringLiteral("请指定监控窗口"));
        return;
    }

    const QTime start = idleStartEdit ? idleStartEdit->time() : QTime(23, 0);
    const QTime now = QTime::currentTime();
    if (!idleArmed) {
        if (now < start) {
            updateIdleStatusLabel(QStringLiteral("等待开始时间 %1").arg(start.toString("HH:mm")));
            return;
        }
        setIdleArmed(true);
    }

    if (isWatchedWindowForeground(watched)) {
        if (countdownActive)
            abortShutdown();
        updateIdleStatusLabel(QStringLiteral("监控中（窗口在前台）"));
        return;
    }

    const int delay = idleDelaySpin ? idleDelaySpin->value() : 60;
    if (!countdownActive)
        scheduleShutdown(delay);

#ifndef Q_OS_WIN
    if (countdownActive && QDateTime::currentDateTimeUtc() >= countdownEndsAt) {
        countdownActive = false;
        QProcess::startDetached(QStringLiteral("shutdown"), QStringList() << QStringLiteral("now"));
        return;
    }
#endif

    const int remaining = (std::max)(0, static_cast<int>(QDateTime::currentDateTimeUtc().secsTo(countdownEndsAt)));
    updateIdleStatusLabel(
        QStringLiteral("已发出关机，剩余约 %1 秒（回到前台将取消）").arg(remaining));
}

void LifeAssistantWidget::setIdleArmed(bool armed)
{
    if (idleArmed == armed)
        return;
    idleArmed = armed;
    QSettings s(QStringLiteral("MyCompany"), QStringLiteral("LifeAssistant"));
    s.setValue(QStringLiteral("idle_armed"), idleArmed);
}

void LifeAssistantWidget::updateIdleStatusLabel(const QString &text)
{
    if (!idleStatusLabel || idleStatusLabel->text() == text)
        return;
    idleStatusLabel->setText(text);
}

void LifeAssistantWidget::scheduleShutdown(int seconds)
{
    if (countdownActive)
        return;
    countdownActive = true;
    const int secs = (std::max)(0, seconds);
    countdownEndsAt = QDateTime::currentDateTimeUtc().addSecs(secs);
#ifdef Q_OS_WIN
    QProcess::startDetached(QStringLiteral("shutdown"),
                            QStringList() << QStringLiteral("/s") << QStringLiteral("/t") << QString::number(secs));
#endif
}

void LifeAssistantWidget::abortShutdown()
{
    if (!countdownActive)
        return;
    countdownActive = false;
#ifdef Q_OS_WIN
    QProcess::startDetached(QStringLiteral("shutdown"), QStringList() << QStringLiteral("/a"));
#endif
}

bool LifeAssistantWidget::isWatchedWindowForeground(const QString &watchedTitle) const
{
    const QString target = watchedTitle.trimmed();
    if (target.isEmpty())
        return false;
    const QString fg = getActiveWindowTitle();
    return fg.contains(target, Qt::CaseInsensitive);
}

void LifeAssistantWidget::checkTasks() {
    QTime now = QTime::currentTime();
    if (now.second() != 0) return;
    for (int i = 0; i < taskTable->rowCount(); ++i) {
        if (!taskTable->cellWidget(i, 0)->findChild<QCheckBox *>()->isChecked()) continue;
        QTime t = qobject_cast<QTimeEdit *>(taskTable->cellWidget(i, 1))->time();
        if (now.hour() == t.hour() && now.minute() == t.minute()) {
            int ty = qobject_cast<QComboBox *>(taskTable->cellWidget(i, 2))->currentIndex();
            if (ty == 0 || (ty == 1 && isCurrentDayWorkday) || (ty == 2 && !isCurrentDayWorkday))
                shutdownSystem();
        }
    }
}

void LifeAssistantWidget::checkWorkDay() {
    networkManager->get(QNetworkRequest(QUrl(
        QString("https://timor.tech/api/holiday/info/%1").arg(QDate::currentDate().toString("yyyy-MM-dd")))));
    networkManager->get(QNetworkRequest(QUrl(
        QString("https://timor.tech/api/holiday/year/%1").arg(QDate::currentDate().year()))));
}

void LifeAssistantWidget::onHolidayDataReceived(QNetworkReply *r) {
    if (r->error() == QNetworkReply::NoError) {
        QByteArray data = r->readAll();
        QJsonDocument doc = QJsonDocument::fromJson(data);
        QJsonObject rt = doc.object();

        if (rt.contains("type") && !rt.contains("holiday")) {
            int t = rt["type"].toObject()["type"].toInt();
            isCurrentDayWorkday = (t == 0 || t == 3);
            QString name = rt.contains("holiday")
                ? rt["holiday"].toObject()["name"].toString()
                : (isCurrentDayWorkday ? "工作日" : "休息日");
            workDayLabel->setText(QString("今日状态：%1").arg(name));
        } else if (rt.contains("holiday")) {
            QJsonObject hMap = rt["holiday"].toObject();
            holidays.clear();
            for (auto it = hMap.begin(); it != hMap.end(); ++it) {
                QJsonObject dayObj = it.value().toObject();
                if (dayObj["holiday"].toBool()) {
                    QDate d = QDate::fromString(dayObj["date"].toString(), "yyyy-MM-dd");
                    holidays.append(d);
                }
            }
            updateHolidayColors();
        }
    }
    r->deleteLater();
}

void LifeAssistantWidget::updateHolidayColors() {
    QTextCharFormat holidayFormat;
    holidayFormat.setForeground(Qt::green);
    holidayFormat.setToolTip("法定节假日/调休");

    for (const QDate &date : holidays)
        calendar->setDateTextFormat(date, holidayFormat);
}

void LifeAssistantWidget::shutdownSystem() {
#ifdef Q_OS_WIN
    QProcess::startDetached("shutdown", QStringList() << "/s" << "/t" << "0");
#else
    QProcess::startDetached("shutdown", QStringList() << "now");
#endif
}

QString LifeAssistantWidget::getActiveWindowTitle() const {
#ifdef Q_OS_WIN
    HWND hwnd = GetForegroundWindow();
    if (!hwnd) return "";
    wchar_t buf[256];
    GetWindowTextW(hwnd, buf, 256);
    return QString::fromWCharArray(buf);
#else
    QProcess p;
    p.start("sh", QStringList() << "-c"
        << "xprop -id $(xprop -root _NET_ACTIVE_WINDOW | cut -d ' ' -f 5) WM_NAME | cut -d '\"' -f 2");
    p.waitForFinished();
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
#endif
}

QString LifeAssistantWidget::getActiveWindowProcessName() const {
#ifdef Q_OS_WIN
    HWND hwnd = GetForegroundWindow();
    if (!hwnd) return "";
    DWORD pid;
    GetWindowThreadProcessId(hwnd, &pid);
    HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!h) return "";
    wchar_t buf[MAX_PATH];
    if (GetModuleBaseNameW(h, NULL, buf, MAX_PATH)) {
        CloseHandle(h);
        return QString::fromWCharArray(buf);
    }
    CloseHandle(h);
    return "";
#else
    QProcess p;
    p.start("sh", QStringList() << "-c"
        << "cat /proc/$(xprop -id $(xprop -root _NET_ACTIVE_WINDOW | cut -d ' ' -f 5) _NET_WM_PID | cut -d ' ' -f 3)/comm");
    p.waitForFinished();
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
#endif
}

// ===================== 电脑合理使用：新增逻辑 =====================

int LifeAssistantWidget::getIdleSeconds() const
{
#ifdef Q_OS_WIN
    LASTINPUTINFO lii;
    lii.cbSize = sizeof(LASTINPUTINFO);
    if (GetLastInputInfo(&lii)) {
        const DWORD now = GetTickCount();
        return static_cast<int>((now - lii.dwTime) / 1000);
    }
    return 0;
#else
    return 0;
#endif
}

int LifeAssistantWidget::idleThresholdSeconds() const
{
    return (idleThresholdSpin ? idleThresholdSpin->value() : 1) * 60;
}

void LifeAssistantWidget::lockWorkStation()
{
#ifdef Q_OS_WIN
    LockWorkStation();
#endif
}

void LifeAssistantWidget::onSecondTick()
{
    // 1) 疲劳提醒：连续使用达到专注时长后进入全屏休息
    const bool fatigueOn = fatigueCheck && fatigueCheck->isChecked();
    if (!fatigueOn) {
        if (fatigueResting) {
            fatigueResting = false;
            if (overlayPurpose == OverlayFatigueRest && restOverlay) {
                restOverlay->stop();
                overlayPurpose = OverlayNone;
            }
        }
    } else if (!fatigueResting && restOverlay && !restOverlay->isActive()) {
        if (continuousSeconds >= workSpin->value() * 60)
            startFatigueRest();
    }

    // 2) 时长限额与夜间管控
    updateLimits();

    // 3) 护眼 / 拉伸 / 喝水轻提醒
    updateHealthReminders();

    // 4) 顶部摘要与统计页刷新
    const bool resting = restOverlay && restOverlay->isActive();
    const QString state = resting ? QStringLiteral("休息中")
                                  : (lastIdleState ? QStringLiteral("离开中") : QStringLiteral("活跃"));
    if (usageSummaryLabel) {
        usageSummaryLabel->setText(QStringLiteral("连续使用 %1 · 今日屏幕 %2 · 状态：%3")
                                       .arg(UsageTracker::prettyDuration(continuousSeconds),
                                            UsageTracker::prettyDuration(usageTracker->todayTotalSeconds()),
                                            state));
    }
    if (todayTotalLabel && featureTabs && featureTabs->currentWidget() == statsTabPage) {
        ++statsTickCounter;
        todayTotalLabel->setText(QStringLiteral("今日屏幕时长：<b style='font-size:20px;color:#007aff;'>%1</b>")
                                     .arg(UsageTracker::prettyDuration(usageTracker->todayTotalSeconds())));
        todayContinuousLabel->setText(QStringLiteral("连续使用：%1 · 状态：%2")
                                          .arg(UsageTracker::prettyDuration(continuousSeconds), state));
        if (statsTickCounter % 5 == 0)
            refreshStatsUi();
    }
}

void LifeAssistantWidget::startFatigueRest()
{
    if (!restOverlay)
        return;

    // 未开启全屏遮罩：轻提醒模式，仅提示并重新计时
    if (restOverlayCheck && !restOverlayCheck->isChecked()) {
        continuousSeconds = 0;
        showToast(QStringLiteral("😴"), QStringLiteral("该休息一下了"),
                  QStringLiteral("您已连续使用 %1 分钟，记得起身活动、远眺放松。").arg(workSpin->value()), 10);
        return;
    }

    fatigueResting = true;
    overlayPurpose = OverlayFatigueRest;
    fatiguePostponeLeft = restPostponeSpin ? restPostponeSpin->value() : 2;

    const int restSec = restSpin->value() * 60;
    restOverlay->startRest(QStringLiteral("😴"), QStringLiteral("该休息一下了"),
        QStringLiteral("您已连续使用电脑 %1 分钟，请离开屏幕休息 %2 分钟，让眼睛和颈椎放松一下。")
            .arg(workSpin->value()).arg(restSpin->value()),
        restSec, fatiguePostponeLeft, QStringLiteral("推迟 5 分钟"));

    if (restLockCheck && restLockCheck->isChecked())
        lockWorkStation();
}

void LifeAssistantWidget::onRestPostpone()
{
    if (!restOverlay)
        return;

    const int snoozeMin = 5;
    if (overlayPurpose == OverlayFatigueRest) {
        if (fatiguePostponeLeft <= 0)
            return;
        --fatiguePostponeLeft;
        fatigueResting = false;
        restOverlay->stop();
        overlayPurpose = OverlayNone;
        // 5 分钟后再次提醒：把连续使用计时推进到距阈值 5 分钟处
        continuousSeconds = qMax(0, workSpin->value() * 60 - snoozeMin * 60);
        return;
    }

    if (overlayPurpose == OverlayNightBlock) {
        if (nightPostponeLeft <= 0)
            return;
        --nightPostponeLeft;
        nightSnoozeUntil = QDateTime::currentDateTime().addSecs(snoozeMin * 60);
        restOverlay->stop();
        overlayPurpose = OverlayNone;
        return;
    }

    if (overlayPurpose == OverlayDailyBlock) {
        if (dailyLimitPostponeLeft <= 0)
            return;
        --dailyLimitPostponeLeft;
        dailyLimitSnoozeUntil = QDateTime::currentDateTime().addSecs(snoozeMin * 60);
        restOverlay->stop();
        overlayPurpose = OverlayNone;
    }
}

void LifeAssistantWidget::onRestFinished()
{
    if (overlayPurpose == OverlayFatigueRest) {
        fatigueResting = false;
        continuousSeconds = 0;
    }
    overlayPurpose = OverlayNone;
}

void LifeAssistantWidget::resetDayCountersIfNeeded()
{
    const QDate today = QDate::currentDate();
    if (limitDay == today)
        return;
    limitDay = today;
    const int maxPostpone = limitPostponeSpin ? limitPostponeSpin->value() : 3;
    dailyLimitPostponeLeft = maxPostpone;
    nightPostponeLeft = maxPostpone;
    dailyLimitSnoozeUntil = QDateTime();
    nightSnoozeUntil = QDateTime();
    appLimitToastAt.clear();
}

void LifeAssistantWidget::updateLimits()
{
    if (!restOverlay)
        return;
    resetDayCountersIfNeeded();

    if (fatigueResting)
        return; // 正在强制休息，不叠加管控遮罩

    bool inNight = false;
    if (nightCheck && nightCheck->isChecked()) {
        const QTime s = nightStartEdit->time();
        const QTime e = nightEndEdit->time();
        const QTime now = QTime::currentTime();
        if (s != e)
            inNight = (s < e) ? (now >= s && now < e) : (now >= s || now < e);
    }

    const int dailyLimitMin = (dailyLimitCheck && dailyLimitCheck->isChecked()) ? dailyLimitSpin->value() : 0;
    const int totalSec = usageTracker->todayTotalSeconds();
    const bool dailyExceeded = dailyLimitMin > 0 && totalSec >= dailyLimitMin * 60;
    const QDateTime nowDt = QDateTime::currentDateTime();

    QString want;
    if (inNight && nowDt >= nightSnoozeUntil)
        want = QStringLiteral("night");
    else if (dailyExceeded && nowDt >= dailyLimitSnoozeUntil)
        want = QStringLiteral("daily");

    const OverlayPurpose wantPurpose = (want == QLatin1String("night")) ? OverlayNightBlock
                                     : (want == QLatin1String("daily")) ? OverlayDailyBlock
                                                                        : OverlayNone;

    // 当前遮罩是疲劳休息，不叠加
    if (restOverlay->isActive() && overlayPurpose == OverlayFatigueRest)
        return;

    if (wantPurpose == OverlayNone) {
        if (overlayPurpose == OverlayNightBlock || overlayPurpose == OverlayDailyBlock) {
            restOverlay->stop();
            overlayPurpose = OverlayNone;
        }
        return;
    }

    if (overlayPurpose == wantPurpose && restOverlay->isActive()) {
        if (wantPurpose == OverlayNightBlock) {
            restOverlay->setBlockSubMessage(QStringLiteral("推迟次数剩余 %1 次；若推迟，5 分钟后会再次提醒。").arg(nightPostponeLeft));
        } else {
            restOverlay->setBlockSubMessage(QStringLiteral("今日已使用 %1，上限 %2 分钟；推迟次数剩余 %3 次。")
                                                .arg(UsageTracker::prettyDuration(totalSec))
                                                .arg(dailyLimitMin)
                                                .arg(dailyLimitPostponeLeft));
        }
        return;
    }

    // 原因切换（如夜间时段结束但总时长仍超限）：先关掉旧遮罩
    if (restOverlay->isActive()) {
        if (overlayPurpose == OverlayNightBlock || overlayPurpose == OverlayDailyBlock) {
            restOverlay->stop();
            overlayPurpose = OverlayNone;
        } else {
            return;
        }
    }

    // 用户离开电脑时不主动弹遮罩（避免无人值守时遮挡屏幕），回到电脑前再弹出
    if (lastIdleState)
        return;

    if (wantPurpose == OverlayNightBlock) {
        overlayPurpose = OverlayNightBlock;
        restOverlay->startBlock(QStringLiteral("🌙"), QStringLiteral("夜间休息时段"),
            QStringLiteral("现在是夜间休息时段（%1 - %2），请放下电脑，好好休息。")
                .arg(nightStartEdit->time().toString("HH:mm"), nightEndEdit->time().toString("HH:mm")),
            QStringLiteral("推迟次数剩余 %1 次；若推迟，5 分钟后会再次提醒。").arg(nightPostponeLeft),
            nightPostponeLeft, QStringLiteral("推迟 5 分钟"));
    } else {
        overlayPurpose = OverlayDailyBlock;
        restOverlay->startBlock(QStringLiteral("⏰"), QStringLiteral("今日屏幕使用已达上限"),
            QStringLiteral("今日已使用 %1，达到上限 %2 分钟。请关闭电脑，让眼睛和身体休息一下。")
                .arg(UsageTracker::prettyDuration(totalSec)).arg(dailyLimitMin),
            QStringLiteral("推迟次数剩余 %1 次；若推迟，5 分钟后会再次提醒。").arg(dailyLimitPostponeLeft),
            dailyLimitPostponeLeft, QStringLiteral("推迟 5 分钟"));
    }
}

void LifeAssistantWidget::updateHealthReminders()
{
    if (!restOverlay)
        return;
    const bool active = !lastIdleState && !restOverlay->isActive();

    if (eyeCheck->isChecked() && active) {
        if (eyeSeconds >= eyeIntervalSpin->value() * 60) {
            eyeSeconds = 0;
            showToast(QStringLiteral("👀"), QStringLiteral("20-20-20 护眼时间"),
                      QStringLiteral("请看向 6 米（20 英尺）外的远处 %1 秒，放松眼部肌肉。").arg(eyeDurationSpin->value()),
                      eyeDurationSpin->value());
        }
    } else if (!eyeCheck->isChecked()) {
        eyeSeconds = 0;
    }

    if (stretchCheck->isChecked() && active) {
        if (stretchSeconds >= stretchIntervalSpin->value() * 60) {
            stretchSeconds = 0;
            static const QStringList tips = {
                QStringLiteral("转转肩颈：缓慢左右各转 10 次，放松斜方肌。"),
                QStringLiteral("站起来走动 2-3 分钟，倒杯水或看看窗外。"),
                QStringLiteral("伸展腰背：双手交叉上举，向上拉伸 15 秒。"),
                QStringLiteral("扩胸运动：双手背后交握，向后展开肩部 15 秒。"),
                QStringLiteral("手腕放松：十指交叉，顺逆时针各转 10 圈。")
            };
            const QString tip = tips.at(stretchTipIndex % tips.size());
            ++stretchTipIndex;
            showToast(QStringLiteral("🧘"), QStringLiteral("久坐提醒"), tip, 8);
        }
    } else if (!stretchCheck->isChecked()) {
        stretchSeconds = 0;
    }

    if (waterCheck->isChecked() && active) {
        if (waterSeconds >= waterIntervalSpin->value() * 60) {
            waterSeconds = 0;
            showToast(QStringLiteral("💧"), QStringLiteral("喝水提醒"),
                      QStringLiteral("起身喝一杯水（约 200ml），补充水分。"), 8);
        }
    } else if (!waterCheck->isChecked()) {
        waterSeconds = 0;
    }
}

void LifeAssistantWidget::enforceAppLimits(const QString &proc)
{
    if (proc.isEmpty() || isSelfProcess(proc))
        return;
    const QList<AppLimit> limits = collectAppLimits();
    if (limits.isEmpty())
        return;

    for (const AppLimit &al : limits) {
        if (!al.enabled || al.minutes <= 0)
            continue;
        const bool match = proc.contains(al.proc, Qt::CaseInsensitive)
                           || al.proc.contains(proc, Qt::CaseInsensitive);
        if (!match)
            continue;

        int used = 0;
        const QList<QPair<QString, int>> apps = usageTracker->allApps(QDate::currentDate());
        for (const auto &kv : apps) {
            if (kv.first.contains(al.proc, Qt::CaseInsensitive) || al.proc.contains(kv.first, Qt::CaseInsensitive))
                used += kv.second;
        }
        if (used < al.minutes * 60)
            continue;

        closeForegroundApp(proc);
        const QDateTime now = QDateTime::currentDateTime();
        if (!appLimitToastAt.contains(proc) || appLimitToastAt.value(proc).secsTo(now) >= 300) {
            appLimitToastAt.insert(proc, now);
            showToast(QStringLiteral("⛔"), QStringLiteral("已达今日使用上限"),
                      QStringLiteral("「%1」今日已使用 %2，超过 %3 分钟上限，已为你关闭。")
                          .arg(proc, UsageTracker::prettyDuration(used))
                          .arg(al.minutes),
                      8);
        }
        return;
    }
}

void LifeAssistantWidget::showToast(const QString &icon, const QString &title, const QString &message, int seconds)
{
    if (!toast)
        return;
    if (toast->isActive()) {
        toastQueue.enqueue(QStringList() << icon << title << message << QString::number(seconds));
        return;
    }
    toast->showMessage(icon, title, message, seconds);
}

void LifeAssistantWidget::onToastFinished()
{
    if (toastQueue.isEmpty())
        return;
    const QStringList next = toastQueue.dequeue();
    if (toast)
        toast->showMessage(next.value(0), next.value(1), next.value(2), next.value(3).toInt());
}

QList<LifeAssistantWidget::AppLimit> LifeAssistantWidget::collectAppLimits() const
{
    QList<AppLimit> out;
    if (!appLimitTable)
        return out;
    for (int r = 0; r < appLimitTable->rowCount(); ++r) {
        const QTableWidgetItem *it = appLimitTable->item(r, 0);
        const QString p = it ? it->text().trimmed() : QString();
        if (p.isEmpty())
            continue;
        const QSpinBox *sp = qobject_cast<QSpinBox *>(appLimitTable->cellWidget(r, 1));
        QWidget *chkHost = appLimitTable->cellWidget(r, 2);
        const QCheckBox *ck = chkHost ? chkHost->findChild<QCheckBox *>() : nullptr;
        AppLimit a;
        a.proc = p;
        a.minutes = sp ? sp->value() : 60;
        a.enabled = ck ? ck->isChecked() : true;
        out.append(a);
    }
    return out;
}

void LifeAssistantWidget::addAppLimitRow(const QString &proc, int minutes, bool enabled)
{
    if (!appLimitTable)
        return;
    const int r = appLimitTable->rowCount();
    appLimitTable->insertRow(r);
    appLimitTable->setItem(r, 0, new QTableWidgetItem(proc));

    QSpinBox *minSpin = new QSpinBox();
    minSpin->setRange(1, 1440);
    minSpin->setValue(minutes > 0 ? minutes : 60);
    minSpin->setSuffix(" 分钟");
    minSpin->setFrame(false);
    appLimitTable->setCellWidget(r, 1, minSpin);

    QWidget *chkHost = new QWidget();
    QHBoxLayout *chkLay = new QHBoxLayout(chkHost);
    chkLay->setContentsMargins(0, 0, 0, 0);
    chkLay->setAlignment(Qt::AlignCenter);
    QCheckBox *chk = new QCheckBox();
    chk->setChecked(enabled);
    chkLay->addWidget(chk);
    appLimitTable->setCellWidget(r, 2, chkHost);

    QPushButton *delBtn = new QPushButton("删除");
    connect(delBtn, &QPushButton::clicked, this, [this, delBtn]() {
        for (int row = 0; row < appLimitTable->rowCount(); ++row) {
            if (appLimitTable->cellWidget(row, 3) == delBtn) {
                appLimitTable->removeRow(row);
                break;
            }
        }
    });
    appLimitTable->setCellWidget(r, 3, delBtn);

    if (proc.isEmpty()) {
        if (QTableWidgetItem *it = appLimitTable->item(r, 0))
            appLimitTable->editItem(it);
    }
}

void LifeAssistantWidget::refreshStatsUi()
{
    if (!usageTracker || !appStatTable || !weekChart || !hourChart)
        return;

    const QDate today = QDate::currentDate();
    const int total = usageTracker->todayTotalSeconds();

    if (todayTotalLabel) {
        todayTotalLabel->setText(QStringLiteral("今日屏幕时长：<b style='font-size:20px;color:#007aff;'>%1</b>")
                                     .arg(UsageTracker::prettyDuration(total)));
    }
    if (todayContinuousLabel) {
        todayContinuousLabel->setText(QStringLiteral("连续使用：%1").arg(UsageTracker::prettyDuration(continuousSeconds)));
    }

    const QList<QPair<QString, int>> apps = usageTracker->topApps(today, 12);
    appStatTable->setRowCount(apps.size());
    for (int i = 0; i < apps.size(); ++i) {
        const QString name = apps.at(i).first;
        const int secs = apps.at(i).second;
        const double pct = (total > 0) ? (100.0 * secs / total) : 0.0;
        appStatTable->setItem(i, 0, new QTableWidgetItem(name));
        appStatTable->setItem(i, 1, new QTableWidgetItem(UsageTracker::prettyDuration(secs)));
        QTableWidgetItem *pctItem = new QTableWidgetItem(QStringLiteral("%1%").arg(pct, 0, 'f', 1));
        pctItem->setTextAlignment(Qt::AlignCenter);
        appStatTable->setItem(i, 2, pctItem);
    }

    // 近 7 天每日使用（分钟）
    QStringList weekLabels;
    QVector<double> weekVals;
    const QList<QPair<QDate, int>> days = usageTracker->lastDays(7);
    for (int i = 0; i < days.size(); ++i) {
        const QDate d = days.at(i).first;
        weekLabels << ((d == today) ? QStringLiteral("今天") : d.toString("M/d"));
        weekVals << (days.at(i).second / 60.0);
    }
    weekChart->setData(weekLabels, weekVals, weekVals.size() - 1);

    // 今日分时使用（分钟）
    const QVector<int> hourly = usageTracker->hourlySeconds(today);
    QStringList hourLabels;
    QVector<double> hourVals;
    for (int h = 0; h < 24; ++h) {
        hourLabels << QString::number(h);
        hourVals << (hourly.value(h, 0) / 60.0);
    }
    hourChart->setData(hourLabels, hourVals, QTime::currentTime().hour());
}

void LifeAssistantWidget::exportStatsCsv()
{
    if (!usageTracker)
        return;
    const QString defaultPath = QDir::homePath() + QStringLiteral("/电脑使用统计_")
                                + QDate::currentDate().toString("yyyyMMdd") + QStringLiteral(".csv");
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("导出使用统计"), defaultPath,
                                                      QStringLiteral("CSV 文件 (*.csv)"));
    if (path.isEmpty())
        return;

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, QStringLiteral("导出失败"), QStringLiteral("无法写入文件：\n%1").arg(path));
        return;
    }

    QTextStream ts(&f);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    ts.setCodec("UTF-8");
#endif
    ts.setGenerateByteOrderMark(true);

    ts << QStringLiteral("日期,程序,使用时长(秒),使用时长\n");
    const QList<QPair<QDate, int>> days = usageTracker->lastDays(7);
    for (const auto &day : days) {
        const QList<QPair<QString, int>> apps = usageTracker->allApps(day.first);
        for (const auto &app : apps) {
            ts << day.first.toString("yyyy-MM-dd") << ','
               << QStringLiteral("\"%1\"").arg(QString(app.first).replace('"', QStringLiteral("\"\""))) << ','
               << app.second << ','
               << UsageTracker::prettyDuration(app.second) << '\n';
        }
    }
    ts << '\n' << QStringLiteral("日期,总时长(秒),总时长\n");
    for (const auto &day : days) {
        ts << day.first.toString("yyyy-MM-dd") << ','
           << day.second << ','
           << UsageTracker::prettyDuration(day.second) << '\n';
    }
    f.close();

    QMessageBox::information(this, QStringLiteral("导出成功"), QStringLiteral("使用统计已导出到：\n%1").arg(path));
}

void LifeAssistantWidget::clearTodayStats()
{
    if (!usageTracker)
        return;
    if (QMessageBox::question(this, QStringLiteral("确认"), QStringLiteral("确定要清空今日的使用统计吗？此操作不可恢复。"))
        != QMessageBox::Yes)
        return;
    usageTracker->clearToday();
    appLimitToastAt.clear();
    refreshStatsUi();
}
