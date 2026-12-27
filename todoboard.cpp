#include "todoboard.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QContextMenuEvent>
#include <QDate>
#include <QDateTime>
#include <QFontMetrics>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QMoveEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSet>
#include <QSettings>
#include <QSignalBlocker>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>

namespace {

const char *kColorPaper      = "#f6f3ec";
const char *kColorPaperLight = "#fffdf7";
const char *kColorCard       = "#fbf8f1";
const char *kColorBorder     = "#ded5c2";
const char *kColorAccent     = "#2f7d5b";
const char *kColorInk        = "#3b3a36";
const char *kColorMuted      = "#9a9282";

// 胶囊尺寸参考 PaperTodo 的贴边胶囊（约 46 逻辑像素高，本程序按物理像素 1:1 渲染，取 64px 高、22px 字号）
const int kCapsuleHeight = 64;
const int kCapsuleIconCx = 34;
const int kCapsuleIconR = 11;
const int kCapsuleTextLeft = 60;
const int kCapsuleTextRightPad = 24;
const int kCapsuleMinWidth = 168;
const int kCapsuleMaxWidth = 460;
const int kCapsuleFontPx = 22;
const int kCapsuleGap = 12;
const int kQuickAddWidth = 348;
const int kEditorWidth = 344;
const int kCapsuleTopMargin = 110;
const int kAddCapsuleWidth = 180;

// 今天完成的待办：沉底并淡化显示；更早完成的待办不再显示在桌面右侧
bool isDoneToday(const TodoItem &it)
{
    return it.done && it.doneAt > 0
           && QDateTime::fromMSecsSinceEpoch(it.doneAt).date() == QDate::currentDate();
}

bool isShownOnDesktop(const TodoItem &it)
{
    if (it.text.trimmed().isEmpty())
        return false;
    return !it.done || isDoneToday(it);
}

} // namespace

// ===================== TodoCapsule =====================

TodoCapsule::TodoCapsule(const QString &itemId, const QString &paperId, TodoBoard *board, QWidget *parent)
    : QWidget(parent), m_itemId(itemId), m_paperId(paperId), m_board(board)
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                   | Qt::WindowDoesNotAcceptFocus);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_QuitOnClose, false);
    setCursor(Qt::PointingHandCursor);
    setMouseTracking(true);
    setFixedSize(220, kCapsuleHeight);
}

QRect TodoCapsule::iconHitRect() const
{
    // 左侧状态方框的可点击热区（比图标略大，便于点中）
    return QRect(kCapsuleIconCx - 18, (height() - 36) / 2, 36, 36);
}

void TodoCapsule::setContent(const QString &text, bool done, const QString &paperTitle)
{
    m_text = text;
    m_done = done;
    m_paperTitle = paperTitle;
    if (done) {
        // 已完成的半透明胶囊不再响应鼠标：不可点击、无悬停高亮、无右键菜单，点击会穿透到下层
        m_hover = false;
        m_iconHover = false;
        setCursor(Qt::ArrowCursor);
        setToolTip(paperTitle.isEmpty() ? text : QStringLiteral("%1\n%2").arg(paperTitle, text));
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
    } else {
        setCursor(Qt::PointingHandCursor);
        const QString hint = QStringLiteral("点击左侧方框标记为已完成");
        setToolTip(paperTitle.isEmpty() ? QStringLiteral("%1\n%2").arg(text, hint)
                                        : QStringLiteral("%1\n%2\n%3").arg(paperTitle, text, hint));
        setAttribute(Qt::WA_TransparentForMouseEvents, false);
    }

    QFont f = font();
    f.setPixelSize(kCapsuleFontPx);
    f.setStrikeOut(done);
    const QFontMetrics fm(f);
    const int tw = fm.horizontalAdvance(text.simplified());
    const int w = qBound(kCapsuleMinWidth, kCapsuleTextLeft + tw + kCapsuleTextRightPad, kCapsuleMaxWidth);
    if (width() != w || height() != kCapsuleHeight)
        setFixedSize(w, kCapsuleHeight);
    update();
}

void TodoCapsule::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    if (m_done)
        p.setOpacity(m_hover ? 0.78 : 0.52); // 已完成：整体淡化
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath path;
    path.addRoundedRect(r, kCapsuleHeight / 2.0, kCapsuleHeight / 2.0);
    p.fillPath(path, QColor(m_hover ? kColorPaperLight : kColorPaper));
    p.setPen(QPen(QColor(m_hover ? kColorAccent : kColorBorder), 1.2));
    p.drawPath(path);

    // 左侧状态图标：已完成显示绿色对勾，未完成显示空方框；鼠标悬停时高亮，提示可点击切换完成
    const QPointF c(kCapsuleIconCx, height() / 2.0);
    if (m_iconHover) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(47, 125, 91, 38));
        p.drawEllipse(c, kCapsuleIconR + 5.0, kCapsuleIconR + 5.0);
    }
    if (m_done) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(kColorAccent));
        p.drawEllipse(c, kCapsuleIconR, kCapsuleIconR);
        QPen tick(Qt::white, 2.6);
        tick.setCapStyle(Qt::RoundCap);
        p.setPen(tick);
        p.drawLine(QPointF(c.x() - 5.0, c.y() + 0.4), QPointF(c.x() - 1.2, c.y() + 4.0));
        p.drawLine(QPointF(c.x() - 1.2, c.y() + 4.0), QPointF(c.x() + 5.4, c.y() - 3.8));
    } else {
        p.setPen(QPen(QColor(m_iconHover ? kColorAccent : "#b9b09c"), 2.0));
        p.setBrush(QColor(m_iconHover ? "#e8f2ec" : kColorPaperLight));
        p.drawRoundedRect(QRectF(c.x() - 10.0, c.y() - 10.0, 20.0, 20.0), 6.0, 6.0);
    }

    QFont f = font();
    f.setPixelSize(kCapsuleFontPx);
    f.setStrikeOut(m_done);
    p.setFont(f);
    p.setPen(QColor(m_done ? kColorMuted : kColorInk));
    const QFontMetrics fm(f);
    const int textLeft = kCapsuleTextLeft;
    const int avail = qMax(10, width() - textLeft - kCapsuleTextRightPad);
    p.drawText(QRect(textLeft, 0, avail, height()), Qt::AlignVCenter | Qt::AlignLeft,
               fm.elidedText(m_text.simplified(), Qt::ElideRight, avail));
}

void TodoCapsule::enterEvent(QEvent *)
{
    if (m_done)
        return;
    m_hover = true;
    update();
}

void TodoCapsule::leaveEvent(QEvent *)
{
    m_hover = false;
    m_iconHover = false;
    update();
}

void TodoCapsule::mouseMoveEvent(QMouseEvent *event)
{
    if (m_done) {
        QWidget::mouseMoveEvent(event);
        return;
    }
    const bool overIcon = iconHitRect().contains(event->pos());
    if (overIcon != m_iconHover) {
        m_iconHover = overIcon;
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void TodoCapsule::mousePressEvent(QMouseEvent *event)
{
    if (m_done) {
        event->ignore();
        return;
    }
    if (event->button() == Qt::LeftButton && m_board) {
        if (iconHitRect().contains(event->pos())) {
            // 点击左侧方框直接切换完成状态，不打开编辑窗口
            m_board->setItemDoneById(m_itemId, true);
            event->accept();
            return;
        }
        m_board->showEditor(m_paperId, m_itemId);
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void TodoCapsule::contextMenuEvent(QContextMenuEvent *event)
{
    if (m_done || !m_board) {
        event->ignore();
        return;
    }
    QMenu menu;
    menu.setStyleSheet(QStringLiteral(
        "QMenu { background: #fffdf8; border: 1px solid #ded5c2; border-radius: 8px; padding: 4px; color: #3b3a36; }"
        "QMenu::item { padding: 6px 18px 6px 12px; border-radius: 5px; }"
        "QMenu::item:selected { background: #efe9db; }"
        "QMenu::separator { height: 1px; background: #e8e1d1; margin: 4px 8px; }"));
    QAction *editAct = menu.addAction(QStringLiteral("📝 编辑所在清单"));
    QAction *doneAct = menu.addAction(m_done ? QStringLiteral("↩ 标记为未完成") : QStringLiteral("✓ 标记为已完成"));
    menu.addSeparator();
    QAction *hideAct = menu.addAction(QStringLiteral("👁 隐藏该清单的桌面胶囊"));
    QAction *delAct = menu.addAction(QStringLiteral("🗑 删除这条待办"));
    QAction *chosen = menu.exec(event->globalPos());
    if (chosen == editAct)
        m_board->showEditor(m_paperId, m_itemId);
    else if (chosen == doneAct)
        m_board->setItemDoneById(m_itemId, !m_done);
    else if (chosen == hideAct)
        m_board->setCapsuleVisible(m_paperId, false);
    else if (chosen == delAct)
        m_board->removeItemById(m_itemId);
}

// ===================== TodoAddCapsule =====================

TodoAddCapsule::TodoAddCapsule(TodoBoard *board, QWidget *parent)
    : QWidget(parent), m_board(board)
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                   | Qt::WindowDoesNotAcceptFocus);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_QuitOnClose, false);
    setCursor(Qt::PointingHandCursor);
    setToolTip(QStringLiteral("点击快捷添加一条待办"));
    setFixedSize(kAddCapsuleWidth, kCapsuleHeight);
}

void TodoAddCapsule::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath path;
    path.addRoundedRect(r, kCapsuleHeight / 2.0, kCapsuleHeight / 2.0);
    p.fillPath(path, QColor(m_hover ? kColorPaperLight : kColorPaper));
    QPen border(QColor(m_hover ? kColorAccent : kColorBorder), 1.2);
    if (!m_hover)
        border.setStyle(Qt::DashLine);
    p.setPen(border);
    p.drawPath(path);

    // 左侧圆形加号
    const QPointF c(kCapsuleIconCx, height() / 2.0);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(kColorAccent));
    p.drawEllipse(c, kCapsuleIconR, kCapsuleIconR);
    QPen plus(Qt::white, 2.4);
    plus.setCapStyle(Qt::RoundCap);
    p.setPen(plus);
    p.drawLine(QPointF(c.x() - 5.0, c.y()), QPointF(c.x() + 5.0, c.y()));
    p.drawLine(QPointF(c.x(), c.y() - 5.0), QPointF(c.x(), c.y() + 5.0));

    QFont f = font();
    f.setPixelSize(20);
    f.setWeight(QFont::DemiBold);
    p.setFont(f);
    p.setPen(QColor(kColorAccent));
    p.drawText(QRect(kCapsuleTextLeft, 0, width() - kCapsuleTextLeft - 16, height()),
               Qt::AlignVCenter | Qt::AlignLeft, QStringLiteral("添加待办"));
}

void TodoAddCapsule::enterEvent(QEvent *)
{
    m_hover = true;
    update();
}

void TodoAddCapsule::leaveEvent(QEvent *)
{
    m_hover = false;
    update();
}

void TodoAddCapsule::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_board) {
        m_board->toggleQuickAdd();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void TodoAddCapsule::contextMenuEvent(QContextMenuEvent *event)
{
    if (!m_board) {
        QWidget::contextMenuEvent(event);
        return;
    }
    QMenu menu;
    menu.setStyleSheet(QStringLiteral(
        "QMenu { background: #fffdf8; border: 1px solid #ded5c2; border-radius: 8px; padding: 4px; color: #3b3a36; }"
        "QMenu::item { padding: 6px 18px 6px 12px; border-radius: 5px; }"
        "QMenu::item:selected { background: #efe9db; }"
        "QMenu::separator { height: 1px; background: #e8e1d1; margin: 4px 8px; }"));
    QAction *addAct = menu.addAction(QStringLiteral("➕ 快捷添加待办"));
    QAction *openAct = menu.addAction(QStringLiteral("📝 打开待办清单"));
    QAction *newAct = menu.addAction(QStringLiteral("🆕 新建待办清单"));
    QAction *chosen = menu.exec(event->globalPos());
    if (chosen == addAct) {
        m_board->openQuickAdd();
    } else if (chosen == openAct) {
        const QString pid = m_board->quickAddPaperId();
        if (!pid.isEmpty())
            m_board->showEditor(pid);
    } else if (chosen == newAct) {
        const QString id = m_board->createPaper();
        m_board->showEditor(id);
    }
}

// ===================== TodoQuickAddCard =====================

TodoQuickAddCard::TodoQuickAddCard(TodoBoard *board, QWidget *parent)
    : QWidget(parent), m_board(board)
{
    // Popup：点击卡片外部自动关闭，回车保存后保持打开便于连续添加
    setWindowFlags(Qt::Popup | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_QuitOnClose, false);
    setFixedWidth(kQuickAddWidth);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(14, 12, 14, 10);
    root->setSpacing(8);

    QHBoxLayout *head = new QHBoxLayout();
    head->setSpacing(8);
    m_titleLabel = new QLabel(QStringLiteral("快捷添加待办"), this);
    m_titleLabel->setStyleSheet(QStringLiteral("font-size: 14px; font-weight: 700; color: %1; background: transparent;").arg(kColorInk));
    m_targetLabel = new QLabel(this);
    m_targetLabel->setStyleSheet(QStringLiteral("font-size: 12px; color: %1; background: transparent;").arg(kColorMuted));
    head->addWidget(m_titleLabel);
    head->addWidget(m_targetLabel, 1, Qt::AlignRight | Qt::AlignVCenter);
    root->addLayout(head);

    m_edit = new QLineEdit(this);
    m_edit->setPlaceholderText(QStringLiteral("输入待办内容，回车保存"));
    m_edit->setMinimumHeight(36);
    m_edit->setStyleSheet(QStringLiteral(
        "QLineEdit { background: #fffdf8; border: 1px solid #ded5c2; border-radius: 8px; padding: 4px 10px; font-size: 15px; color: %1; selection-background-color: #cfe6da; }"
        "QLineEdit:focus { border-color: %2; }").arg(kColorInk, kColorAccent));
    connect(m_edit, &QLineEdit::returnPressed, this, &TodoQuickAddCard::submit);
    root->addWidget(m_edit);

    m_hintLabel = new QLabel(QStringLiteral("回车保存并可连续添加 · Esc 或点击空白处关闭"), this);
    m_hintLabel->setStyleSheet(QStringLiteral("font-size: 12px; color: #a8a091; background: transparent;"));
    root->addWidget(m_hintLabel);
}

void TodoQuickAddCard::openFor(const QString &paperTitle)
{
    m_targetLabel->setText(paperTitle.isEmpty() ? QString()
                                                : QStringLiteral("添加到：%1").arg(paperTitle));
    m_edit->clear();
    adjustSize();
}

void TodoQuickAddCard::focusInput()
{
    m_edit->setFocus();
}

void TodoQuickAddCard::submit()
{
    const QString text = m_edit->text().trimmed();
    if (text.isEmpty()) {
        hide();
        return;
    }
    if (m_board)
        m_board->submitQuickAdd(text);
    m_edit->clear();
    m_edit->setFocus();
}

void TodoQuickAddCard::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath path;
    path.addRoundedRect(r, 14.0, 14.0);
    p.fillPath(path, QColor(kColorCard));
    p.setPen(QPen(QColor(kColorBorder), 1.0));
    p.drawPath(path);
}

void TodoQuickAddCard::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        hide();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

// ===================== TodoPaperWindow =====================

TodoPaperWindow::TodoPaperWindow(const QString &paperId, TodoBoard *board, QWidget *parent)
    : QWidget(parent), m_paperId(paperId), m_board(board)
{
    m_source = QStringLiteral("win-") + paperId;
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_QuitOnClose, false);
    setFixedWidth(kEditorWidth);
    installEventFilter(this); // 卡片空白处也可按住拖动

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(14, 10, 14, 12);
    root->setSpacing(8);

    m_titleBar = new QWidget(this);
    m_titleBar->setStyleSheet(QStringLiteral("background: transparent;"));
    m_titleBar->setCursor(Qt::SizeAllCursor);
    m_titleBar->installEventFilter(this);
    QHBoxLayout *tb = new QHBoxLayout(m_titleBar);
    tb->setContentsMargins(0, 0, 0, 0);
    tb->setSpacing(6);

    m_dragLabel = new QLabel(QStringLiteral("📝"), m_titleBar);
    m_dragLabel->setStyleSheet(QStringLiteral("font-size: 18px; background: transparent;"));
    m_dragLabel->setCursor(Qt::SizeAllCursor);
    m_dragLabel->setToolTip(QStringLiteral("按住拖动窗口"));
    m_dragLabel->installEventFilter(this);

    m_titleEdit = new QLineEdit(m_titleBar);
    m_titleEdit->setPlaceholderText(QStringLiteral("标题（可选）"));
    m_titleEdit->setFrame(false);
    m_titleEdit->setStyleSheet(QStringLiteral(
        "QLineEdit { background: transparent; border: none; font-size: 15px; font-weight: 600; color: %1; padding: 2px 0; }").arg(kColorInk));
    if (const TodoPaper *p = m_board ? m_board->paper(m_paperId) : nullptr)
        m_titleEdit->setText(p->title);

    const QString toolBtnStyle = QStringLiteral(
        "QToolButton { background: transparent; border: none; color: #8a8375; font-size: 15px; border-radius: 6px; }"
        "QToolButton:hover { background: #efe9db; color: #3b3a36; }");
    QToolButton *foldBtn = new QToolButton(m_titleBar);
    foldBtn->setText(QStringLiteral("–"));
    foldBtn->setToolTip(QStringLiteral("折叠为桌面胶囊"));
    foldBtn->setCursor(Qt::PointingHandCursor);
    foldBtn->setFixedSize(28, 28);
    foldBtn->setStyleSheet(toolBtnStyle);

    QToolButton *closeBtn = new QToolButton(m_titleBar);
    closeBtn->setText(QStringLiteral("✕"));
    closeBtn->setToolTip(QStringLiteral("关闭窗口（胶囊仍保留）"));
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setFixedSize(28, 28);
    closeBtn->setStyleSheet(toolBtnStyle);

    tb->addWidget(m_dragLabel);
    tb->addWidget(m_titleEdit, 1);
    tb->addWidget(foldBtn);
    tb->addWidget(closeBtn);
    root->addWidget(m_titleBar);

    m_scroll = new QScrollArea(this);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setStyleSheet(QStringLiteral(
        "QScrollArea { background: transparent; border: none; }"
        "QScrollArea > QWidget > QWidget { background: transparent; }"
        "QScrollBar:vertical { width: 6px; background: transparent; margin: 0; }"
        "QScrollBar::handle:vertical { background: #d8d0bd; border-radius: 3px; min-height: 20px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"));
    root->addWidget(m_scroll, 1);

    QPushButton *addBtn = new QPushButton(QStringLiteral("＋ 添加待办"), this);
    addBtn->setCursor(Qt::PointingHandCursor);
    addBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background: %1; color: white; border: none; border-radius: 8px; padding: 9px 10px; font-size: 15px; font-weight: 600; }"
        "QPushButton:hover { background: #27694c; }").arg(kColorAccent));
    root->addWidget(addBtn);

    connect(addBtn, &QPushButton::clicked, this, [this]() {
        const TodoPaper *p = m_board ? m_board->paper(m_paperId) : nullptr;
        const int n = p ? p->items.size() : 0;
        if (m_board)
            m_board->insertItem(m_paperId, n);
        focusRow(n);
    });
    connect(foldBtn, &QToolButton::clicked, this, &QWidget::hide);
    connect(closeBtn, &QToolButton::clicked, this, &QWidget::hide);
    connect(m_titleEdit, &QLineEdit::textEdited, this, [this](const QString &t) {
        if (m_board)
            m_board->setPaperTitle(m_paperId, t, m_source);
    });

    rebuildRows();
}

void TodoPaperWindow::applyRowStyle(QLineEdit *edit, bool done)
{
    if (!edit)
        return;
    QFont f = edit->font();
    f.setStrikeOut(done);
    edit->setFont(f);
    edit->setStyleSheet(done
        ? QStringLiteral("QLineEdit { background: transparent; border: none; font-size: 15px; color: #a8a091; padding: 3px 0; selection-background-color: #e6e0d2; }")
        : QStringLiteral("QLineEdit { background: transparent; border: none; font-size: 15px; color: #3b3a36; padding: 3px 0; selection-background-color: #cfe6da; }"));
}

QWidget *TodoPaperWindow::createRow(int index)
{
    const TodoPaper *p = m_board ? m_board->paper(m_paperId) : nullptr;
    if (!p || index < 0 || index >= p->items.size())
        return nullptr;
    const TodoItem item = p->items.at(index);

    QWidget *row = new QWidget;
    row->setStyleSheet(QStringLiteral("background: transparent;"));
    QHBoxLayout *h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(6);

    QCheckBox *cb = new QCheckBox(row);
    cb->setCursor(Qt::PointingHandCursor);
    cb->setStyleSheet(QStringLiteral(
        "QCheckBox { background: transparent; spacing: 0px; }"
        "QCheckBox::indicator { width: 19px; height: 19px; border: 2px solid #b9b09c; border-radius: 5px; background: #fffdf8; }"
        "QCheckBox::indicator:hover { border-color: #2f7d5b; }"
        "QCheckBox::indicator:checked { background: #2f7d5b; border-color: #2f7d5b; }"));
    cb->setChecked(item.done);

    QLineEdit *edit = new QLineEdit(row);
    edit->setText(item.text);
    edit->setPlaceholderText(QStringLiteral("输入待办内容，回车新增下一条"));
    edit->setFrame(false);
    edit->setMinimumHeight(30);

    QToolButton *del = new QToolButton(row);
    del->setText(QStringLiteral("✕"));
    del->setCursor(Qt::PointingHandCursor);
    del->setFixedSize(26, 26);
    del->setStyleSheet(QStringLiteral(
        "QToolButton { background: transparent; border: none; color: #b3ab9a; font-size: 14px; border-radius: 6px; }"
        "QToolButton:hover { background: #f3e3dd; color: #c0563f; }"));

    h->addWidget(cb, 0, Qt::AlignVCenter);
    h->addWidget(edit, 1);
    h->addWidget(del, 0, Qt::AlignVCenter);

    RowWidgets rw;
    rw.check = cb;
    rw.edit = edit;
    rw.del = del;
    m_rows.append(rw);
    applyRowStyle(edit, item.done);

    connect(cb, &QCheckBox::toggled, this, [this, index, edit](bool on) {
        applyRowStyle(edit, on);
        if (m_board)
            m_board->setItemDone(m_paperId, index, on, m_source);
    });
    connect(edit, &QLineEdit::textEdited, this, [this, index](const QString &t) {
        if (m_board)
            m_board->setItemText(m_paperId, index, t, m_source);
    });
    connect(edit, &QLineEdit::returnPressed, this, [this, index]() {
        if (m_board)
            m_board->insertItem(m_paperId, index + 1);
        focusRow(index + 1);
    });
    connect(del, &QToolButton::clicked, this, [this, index]() {
        if (m_board)
            m_board->removeItem(m_paperId, index);
    });
    return row;
}

void TodoPaperWindow::rebuildRows(int focusIndex)
{
    const TodoPaper *p = m_board ? m_board->paper(m_paperId) : nullptr;
    const QList<TodoItem> items = p ? p->items : QList<TodoItem>();

    QWidget *old = m_scroll->takeWidget();
    if (old)
        old->deleteLater();
    m_rows.clear();

    QWidget *host = new QWidget();
    host->setStyleSheet(QStringLiteral("background: transparent;"));
    QVBoxLayout *v = new QVBoxLayout(host);
    v->setContentsMargins(0, 0, 2, 0);
    v->setSpacing(4);

    if (items.isEmpty()) {
        QLabel *empty = new QLabel(QStringLiteral("还没有待办，点击下方“＋ 添加待办”开始记录。"), host);
        empty->setWordWrap(true);
        empty->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; padding: 10px 2px; background: transparent;").arg(kColorMuted));
        v->addWidget(empty);
    }
    for (int i = 0; i < items.size(); ++i) {
        if (QWidget *row = createRow(i))
            v->addWidget(row);
    }
    v->addStretch(1);
    m_scroll->setWidget(host);

    int rowsH = 0;
    if (items.isEmpty())
        rowsH = 60;
    else
        rowsH = items.size() * 38 + 6;
    const int listH = qBound(60, rowsH + 8, 400);
    setFixedSize(kEditorWidth, 10 + 30 + 8 + listH + 8 + 38 + 12);

    // 窗口变高后不要跑出屏幕
    if (isVisible()) {
        if (QScreen *scr = QGuiApplication::primaryScreen()) {
            const QRect avail = scr->availableGeometry();
            if (y() + height() > avail.bottom() - 8)
                move(x(), qMax(avail.top() + 8, avail.bottom() - height() - 8));
        }
    }

    if (focusIndex >= 0 && focusIndex < m_rows.size()) {
        QPointer<QLineEdit> edit = m_rows.at(focusIndex).edit;
        QTimer::singleShot(0, this, [edit]() {
            if (edit) {
                edit->setFocus();
                edit->setCursorPosition(edit->text().size());
            }
        });
    }
}

void TodoPaperWindow::focusRow(int index)
{
    if (index < 0 || index >= m_rows.size())
        return;
    QPointer<QLineEdit> edit = m_rows.at(index).edit;
    QPointer<QScrollArea> scroll = m_scroll;
    QTimer::singleShot(0, this, [edit, scroll]() {
        if (edit) {
            if (scroll)
                scroll->ensureWidgetVisible(edit, 0, 20);
            edit->setFocus();
            edit->setCursorPosition(edit->text().size());
        }
    });
}

void TodoPaperWindow::focusItem(const QString &itemId)
{
    if (!m_board || !m_scroll || itemId.isEmpty())
        return;
    QString pid;
    int idx = -1;
    if (!m_board->findItem(itemId, &pid, &idx) || pid != m_paperId)
        return;
    focusRow(idx);
}

void TodoPaperWindow::refreshFromModel()
{
    if (!m_board)
        return;
    const TodoPaper *p = m_board->paper(m_paperId);
    if (!p)
        return;
    if (p->items.size() != m_rows.size()) {
        rebuildRows();
        return;
    }
    if (m_titleEdit && m_titleEdit->text() != p->title) {
        QSignalBlocker blocker(m_titleEdit);
        m_titleEdit->setText(p->title);
    }
    for (int i = 0; i < m_rows.size(); ++i) {
        RowWidgets &rw = m_rows[i];
        const TodoItem &it = p->items.at(i);
        {
            QSignalBlocker blocker(rw.check);
            rw.check->setChecked(it.done);
        }
        if (rw.edit->text() != it.text) {
            QSignalBlocker blocker(rw.edit);
            rw.edit->setText(it.text);
        }
        applyRowStyle(rw.edit, it.done);
    }
}

void TodoPaperWindow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath path;
    path.addRoundedRect(r, 14.0, 14.0);
    p.fillPath(path, QColor(kColorCard));
    p.setPen(QPen(QColor(kColorBorder), 1.0));
    p.drawPath(path);
}

void TodoPaperWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        hide();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void TodoPaperWindow::closeEvent(QCloseEvent *event)
{
    event->ignore();
    hide();
}

void TodoPaperWindow::moveEvent(QMoveEvent *event)
{
    QWidget::moveEvent(event);
    if (m_board && isVisible())
        m_board->setEditorPosition(m_paperId, x(), y());
}

bool TodoPaperWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_dragLabel || watched == m_titleBar || watched == this) {
        if (event->type() == QEvent::MouseButtonPress) {
            QMouseEvent *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton) {
                m_dragging = true;
                m_dragOffset = me->globalPos() - frameGeometry().topLeft();
                setCursor(Qt::ClosedHandCursor);
                return true;
            }
        } else if (event->type() == QEvent::MouseMove && m_dragging) {
            QMouseEvent *me = static_cast<QMouseEvent *>(event);
            move(me->globalPos() - m_dragOffset);
            return true;
        } else if (event->type() == QEvent::MouseButtonRelease && m_dragging) {
            m_dragging = false;
            unsetCursor();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

// ===================== TodoBoard =====================

TodoBoard::TodoBoard(QObject *parent) : QObject(parent)
{
    m_addCapsule = new TodoAddCapsule(this);

    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(400);
    connect(&m_saveTimer, &QTimer::timeout, this, &TodoBoard::saveNow);

    // 跨天后把“昨天完成”的待办从右侧隐藏
    m_lastDay = QDate::currentDate();
    m_dayTimer.setInterval(30000);
    connect(&m_dayTimer, &QTimer::timeout, this, [this]() {
        const QDate today = QDate::currentDate();
        if (today == m_lastDay)
            return;
        m_lastDay = today;
        syncCapsules();
        layoutCapsules();
        emit papersChanged();
    });
    m_dayTimer.start();

    load();

    if (QScreen *scr = QGuiApplication::primaryScreen()) {
        connect(scr, &QScreen::availableGeometryChanged, this, [this](const QRect &) { layoutCapsules(); });
        connect(scr, &QScreen::geometryChanged, this, [this](const QRect &) { layoutCapsules(); });
    }
}

TodoBoard::~TodoBoard()
{
    if (m_saveTimer.isActive()) {
        m_saveTimer.stop();
        saveNow();
    }
    const auto caps = m_capsules;
    m_capsules.clear();
    for (TodoCapsule *cap : caps) {
        if (cap) {
            cap->hide();
            delete cap;
        }
    }
    const auto wins = m_windows;
    m_windows.clear();
    for (TodoPaperWindow *w : wins) {
        if (w) {
            w->hide();
            delete w;
        }
    }
    if (m_addCapsule) {
        m_addCapsule->hide();
        delete m_addCapsule;
        m_addCapsule = nullptr;
    }
    if (m_quickAdd) {
        m_quickAdd->hide();
        delete m_quickAdd;
        m_quickAdd = nullptr;
    }
}

TodoPaper *TodoBoard::findPaper(const QString &id)
{
    for (TodoPaper &p : m_papers)
        if (p.id == id)
            return &p;
    return nullptr;
}

const TodoPaper *TodoBoard::findPaper(const QString &id) const
{
    for (const TodoPaper &p : m_papers)
        if (p.id == id)
            return &p;
    return nullptr;
}

const TodoPaper *TodoBoard::paper(const QString &id) const
{
    return findPaper(id);
}

bool TodoBoard::findItem(const QString &itemId, QString *paperId, int *index) const
{
    if (itemId.isEmpty())
        return false;
    for (const TodoPaper &p : m_papers) {
        for (int i = 0; i < p.items.size(); ++i) {
            if (p.items.at(i).id == itemId) {
                if (paperId)
                    *paperId = p.id;
                if (index)
                    *index = i;
                return true;
            }
        }
    }
    return false;
}

QString TodoBoard::displayTitle(const TodoPaper &paper)
{
    const QString t = paper.title.trimmed();
    if (!t.isEmpty())
        return t;
    for (const TodoItem &it : paper.items) {
        const QString s = it.text.trimmed();
        if (!s.isEmpty())
            return s;
    }
    return QStringLiteral("未命名待办");
}

QRect TodoBoard::primaryAvail() const
{
    if (QScreen *scr = QGuiApplication::primaryScreen())
        return scr->availableGeometry();
    return QRect(0, 0, 1280, 720);
}

void TodoBoard::load()
{
    QSettings s(QStringLiteral("MyCompany"), QStringLiteral("LifeAssistant"));
    m_papers.clear();
    QSet<QString> usedItemIds;
    bool needPersist = false;

    const QByteArray raw = s.value(QStringLiteral("todo_papers_v1")).toByteArray();
    if (!raw.isEmpty()) {
        const QJsonArray arr = QJsonDocument::fromJson(raw).array();
        for (const QJsonValue &v : arr) {
            const QJsonObject o = v.toObject();
            TodoPaper p;
            p.id = o.value(QStringLiteral("id")).toString();
            if (p.id.isEmpty())
                p.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            p.title = o.value(QStringLiteral("title")).toString();
            p.capsuleVisible = o.value(QStringLiteral("visible")).toBool(true);
            p.editorX = o.value(QStringLiteral("ex")).toInt(-1);
            p.editorY = o.value(QStringLiteral("ey")).toInt(-1);
            const QJsonArray items = o.value(QStringLiteral("items")).toArray();
            for (const QJsonValue &iv : items) {
                const QJsonObject io = iv.toObject();
                TodoItem it;
                it.id = io.value(QStringLiteral("i")).toString();
                it.text = io.value(QStringLiteral("t")).toString();
                it.done = io.value(QStringLiteral("d")).toBool(false);
                it.doneAt = static_cast<qint64>(io.value(QStringLiteral("da")).toDouble(0));
                // 旧数据里已完成但没有完成时间：视为今天完成，先显示，跨天后自动隐藏。
                // 必须立刻把补出的时间写回存储，否则每次启动都会被重新当成“今天完成”。
                if (it.done && it.doneAt <= 0) {
                    it.doneAt = QDateTime::currentMSecsSinceEpoch();
                    needPersist = true;
                }
                if (!it.done && it.doneAt != 0) {
                    it.doneAt = 0;
                    needPersist = true;
                }
                if (it.id.isEmpty() || usedItemIds.contains(it.id))
                    it.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
                usedItemIds.insert(it.id);
                p.items.append(it);
            }
            m_papers.append(p);
        }
    }

    if (m_papers.isEmpty()) {
        TodoPaper p;
        p.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        p.title = QStringLiteral("待办清单");
        m_papers.append(p);
        m_saveTimer.start(600);
    }

    syncCapsules();
    layoutCapsules();
    if (needPersist)
        saveNow();
}

void TodoBoard::scheduleSave()
{
    m_saveTimer.start(400);
}

void TodoBoard::saveNow()
{
    m_saveTimer.stop();
    QJsonArray arr;
    for (const TodoPaper &p : m_papers) {
        QJsonObject o;
        o[QStringLiteral("id")] = p.id;
        o[QStringLiteral("title")] = p.title;
        o[QStringLiteral("visible")] = p.capsuleVisible;
        o[QStringLiteral("ex")] = p.editorX;
        o[QStringLiteral("ey")] = p.editorY;
        QJsonArray items;
        for (const TodoItem &it : p.items) {
            QJsonObject io;
            io[QStringLiteral("i")] = it.id;
            io[QStringLiteral("t")] = it.text;
            io[QStringLiteral("d")] = it.done;
            io[QStringLiteral("da")] = static_cast<double>(it.doneAt);
            items.append(io);
        }
        o[QStringLiteral("items")] = items;
        arr.append(o);
    }
    QSettings s(QStringLiteral("MyCompany"), QStringLiteral("LifeAssistant"));
    s.setValue(QStringLiteral("todo_papers_v1"), QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

// 每条有内容的待办对应一个桌面胶囊：新增/修改/删除待办时同步增删
void TodoBoard::syncCapsules()
{
    QSet<QString> wanted;
    for (const TodoPaper &p : m_papers) {
        for (const TodoItem &it : p.items) {
            if (!isShownOnDesktop(it))
                continue;
            wanted.insert(it.id);
            TodoCapsule *cap = m_capsules.value(it.id, nullptr);
            if (!cap) {
                cap = new TodoCapsule(it.id, p.id, this);
                m_capsules.insert(it.id, cap);
            }
            cap->setContent(it.text, it.done, displayTitle(p));
        }
    }
    const QStringList keys = m_capsules.keys();
    for (const QString &id : keys) {
        if (!wanted.contains(id)) {
            TodoCapsule *cap = m_capsules.take(id);
            if (cap) {
                cap->hide();
                cap->deleteLater();
            }
        }
    }
}

void TodoBoard::layoutCapsules()
{
    const QRect avail = primaryAvail();
    const int top = avail.top() + kCapsuleTopMargin;
    const int bottom = avail.bottom() - 8;

    // 未完成排在上面，今天完成的沉到底部
    QList<TodoCapsule *> activeCaps;
    QList<TodoCapsule *> doneCaps;
    for (const TodoPaper &p : m_papers) {
        for (const TodoItem &it : p.items) {
            if (!isShownOnDesktop(it))
                continue;
            TodoCapsule *cap = m_capsules.value(it.id, nullptr);
            if (!cap)
                continue;
            if (!p.capsuleVisible) {
                cap->hide();
                continue;
            }
            if (it.done)
                doneCaps.append(cap);
            else
                activeCaps.append(cap);
        }
    }
    QList<TodoCapsule *> visibleCaps = activeCaps;
    visibleCaps.append(doneCaps);

    const int h = kCapsuleHeight;
    const int n = visibleCaps.size();
    const int addH = m_addCapsule ? m_addCapsule->height() : h;
    const int availH = qMax(h, bottom - top);

    // 顶部固定显示“添加待办”入口胶囊，待办胶囊依次排在它下方，互不遮挡
    int gap = kCapsuleGap;
    if (n > 0 && addH + n * h + n * gap > availH)
        gap = qMax(2, (availH - addH - n * h) / n);

    int y = top;
    if (m_addCapsule) {
        const int w = m_addCapsule->width();
        const int x = avail.right() - w - 4;
        m_addCapsule->move(x, y);
        if (!m_addCapsule->isVisible())
            m_addCapsule->show();
        m_addCapsule->raise();
        y += addH + gap;
    }
    const int capsBottom = bottom - h; // 待办胶囊最底部可用的位置
    for (TodoCapsule *cap : visibleCaps) {
        const int w = cap->width();
        const int x = avail.right() - w - 4;
        int yy = qMin(y, qMax(top, capsBottom));
        cap->move(x, yy);
        if (!cap->isVisible())
            cap->show();
        cap->raise();
        y = yy + h + gap;
    }
}

void TodoBoard::afterMutation(const QString &paperId, const QString &source)
{
    Q_UNUSED(source);
    scheduleSave();
    syncCapsules();
    layoutCapsules();

    for (auto it = m_windows.begin(); it != m_windows.end(); ++it) {
        if (it.key() == paperId && it.value() && it.value()->isVisible())
            it.value()->refreshFromModel();
    }

    emit papersChanged();
}

QString TodoBoard::createPaper(const QString &title)
{
    TodoPaper p;
    p.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    p.title = title.trimmed();
    p.capsuleVisible = true;
    m_papers.append(p);
    const QString id = m_papers.last().id;

    syncCapsules();
    layoutCapsules();
    scheduleSave();
    emit papersChanged();
    return id;
}

void TodoBoard::deletePaper(const QString &id)
{
    for (int i = 0; i < m_papers.size(); ++i) {
        if (m_papers.at(i).id == id) {
            m_papers.removeAt(i);
            break;
        }
    }
    if (TodoPaperWindow *w = m_windows.take(id)) {
        w->hide();
        w->deleteLater();
    }

    syncCapsules();
    layoutCapsules();
    scheduleSave();
    emit papersChanged();
}

void TodoBoard::setPaperTitle(const QString &id, const QString &title, const QString &source)
{
    TodoPaper *p = findPaper(id);
    if (!p || p->title == title)
        return;
    p->title = title;
    afterMutation(id, source);
}

void TodoBoard::setCapsuleVisible(const QString &id, bool visible)
{
    TodoPaper *p = findPaper(id);
    if (!p || p->capsuleVisible == visible)
        return;
    p->capsuleVisible = visible;
    layoutCapsules();
    scheduleSave();
    emit papersChanged();
}

void TodoBoard::setItemDone(const QString &paperId, int index, bool done, const QString &source)
{
    TodoPaper *p = findPaper(paperId);
    if (!p || index < 0 || index >= p->items.size())
        return;
    if (p->items[index].done == done)
        return;
    p->items[index].done = done;
    p->items[index].doneAt = done ? QDateTime::currentMSecsSinceEpoch() : 0;
    afterMutation(paperId, source);
}

void TodoBoard::setItemDoneById(const QString &itemId, bool done, const QString &source)
{
    QString pid;
    int idx = -1;
    if (!findItem(itemId, &pid, &idx))
        return;
    setItemDone(pid, idx, done, source);
}

void TodoBoard::setItemText(const QString &paperId, int index, const QString &text, const QString &source)
{
    TodoPaper *p = findPaper(paperId);
    if (!p || index < 0 || index >= p->items.size())
        return;
    if (p->items[index].text == text)
        return;
    p->items[index].text = text;
    afterMutation(paperId, source);
}

void TodoBoard::insertItem(const QString &paperId, int index, const QString &text)
{
    TodoPaper *p = findPaper(paperId);
    if (!p)
        return;
    index = qBound(0, index, p->items.size());
    TodoItem it;
    it.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    it.text = text;
    it.done = false;
    p->items.insert(index, it);
    afterMutation(paperId, QString());
}

void TodoBoard::removeItem(const QString &paperId, int index)
{
    TodoPaper *p = findPaper(paperId);
    if (!p || index < 0 || index >= p->items.size())
        return;
    p->items.removeAt(index);
    afterMutation(paperId, QString());
}

void TodoBoard::removeItemById(const QString &itemId)
{
    QString pid;
    int idx = -1;
    if (!findItem(itemId, &pid, &idx))
        return;
    removeItem(pid, idx);
}

void TodoBoard::showEditor(const QString &id, const QString &focusItemId)
{
    TodoPaper *p = findPaper(id);
    if (!p)
        return;
    hideQuickAdd();

    TodoPaperWindow *w = m_windows.value(id, nullptr);
    if (!w) {
        w = new TodoPaperWindow(id, this);
        m_windows.insert(id, w);
    }

    if (!w->isVisible()) {
        const QRect avail = primaryAvail();
        int x = p->editorX;
        int y = p->editorY;
        const bool off = (x < 0 || y < 0 || x + w->width() > avail.right() + 40 || y + w->height() > avail.bottom() + 40);
        if (off) {
            // 初始弹出在屏幕中部（不再紧贴右侧），之后可自由拖动并记住位置
            x = avail.center().x() - w->width() / 2;
            y = avail.top() + qMax(60, (avail.height() - w->height()) / 2 - 40);
            x = qBound(avail.left() + 12, x, qMax(avail.left() + 12, avail.right() - w->width() - 12));
            y = qBound(avail.top() + 12, y, qMax(avail.top() + 12, avail.bottom() - w->height() - 12));
        }
        w->move(x, y);
    }
    w->show();
    w->raise();
    w->activateWindow();
    setEditorPosition(id, w->x(), w->y());
    if (!focusItemId.isEmpty())
        w->focusItem(focusItemId);
}

void TodoBoard::hideEditor(const QString &id)
{
    if (TodoPaperWindow *w = m_windows.value(id, nullptr))
        w->hide();
}

void TodoBoard::toggleEditor(const QString &id)
{
    TodoPaperWindow *w = m_windows.value(id, nullptr);
    if (w && w->isVisible())
        w->hide();
    else
        showEditor(id);
}

void TodoBoard::setEditorPosition(const QString &id, int x, int y)
{
    TodoPaper *p = findPaper(id);
    if (!p)
        return;
    if (p->editorX == x && p->editorY == y)
        return;
    p->editorX = x;
    p->editorY = y;
    scheduleSave();
}

QString TodoBoard::quickAddPaperId() const
{
    // 优先追加到当前在桌面显示胶囊的清单，其次任意一张已有清单
    for (const TodoPaper &p : m_papers) {
        if (p.capsuleVisible)
            return p.id;
    }
    if (!m_papers.isEmpty())
        return m_papers.first().id;
    return QString();
}

void TodoBoard::toggleQuickAdd()
{
    if (m_quickAdd && m_quickAdd->isVisible())
        hideQuickAdd();
    else
        openQuickAdd();
}

void TodoBoard::openQuickAdd()
{
    QString pid = quickAddPaperId();
    if (pid.isEmpty())
        pid = createPaper(QStringLiteral("待办清单"));
    const TodoPaper *p = findPaper(pid);
    if (!p)
        return;

    if (!m_quickAdd)
        m_quickAdd = new TodoQuickAddCard(this);
    m_quickAdd->openFor(displayTitle(*p));

    // 紧贴“添加待办”入口胶囊左侧弹出
    const QRect avail = primaryAvail();
    const int w = m_quickAdd->width();
    const int h = m_quickAdd->height();
    int x = avail.right() - 4 - w - 8;
    int y = avail.top() + kCapsuleTopMargin;
    if (m_addCapsule) {
        x = m_addCapsule->x() - w - 8;
        y = m_addCapsule->y();
    }
    x = qMax(avail.left() + 8, x);
    y = qBound(avail.top() + 8, y, qMax(avail.top() + 8, avail.bottom() - h - 8));
    m_quickAdd->move(x, y);
    m_quickAdd->show();
    m_quickAdd->raise();
    m_quickAdd->activateWindow();
    m_quickAdd->focusInput();
}

void TodoBoard::hideQuickAdd()
{
    if (m_quickAdd && m_quickAdd->isVisible())
        m_quickAdd->hide();
}

void TodoBoard::submitQuickAdd(const QString &text)
{
    const QString t = text.trimmed();
    if (t.isEmpty())
        return;
    QString pid = quickAddPaperId();
    if (pid.isEmpty())
        pid = createPaper(QStringLiteral("待办清单"));
    TodoPaper *p = findPaper(pid);
    if (!p)
        return;
    insertItem(pid, p->items.size(), t);
}

// ===================== TodoPageWidget =====================

TodoPageWidget::TodoPageWidget(TodoBoard *board, QWidget *parent)
    : QWidget(parent), m_board(board)
{
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(18, 16, 18, 16);
    root->setSpacing(10);

    QLabel *title = new QLabel(QStringLiteral("📝 桌面待办便签"), this);
    title->setStyleSheet(QStringLiteral("font-size: 18px; font-weight: 700; color: #1d1d1f;"));
    root->addWidget(title);

    QLabel *desc = new QLabel(
        QStringLiteral("每条待办都会在屏幕右侧生成一个贴边胶囊并始终置顶，直接显示待办内容，无需点开查看；"
                       "直接点击胶囊最左侧的方框即可标记完成，点击胶囊其他位置打开所在清单的编辑窗口。"
                       "今天完成的待办会变成半透明胶囊并自动沉到底部，不再响应鼠标点击（点击会穿透到下层），需要恢复未完成时在清单编辑窗口或待办管理页里取消勾选；"
                       "过了当天（第二天起）自动从右侧隐藏，仍保留在清单里可随时取消完成；"
                       "窗口按住顶部或卡片空白处可自由拖动，位置会自动记住。"
                       "屏幕右侧最上方始终显示“添加待办”入口胶囊，点击即可快捷输入并回车保存，没有待办时也能随时记录。"
                       "勾选下方列表可控制某张清单是否在桌面显示胶囊。"), this);
    desc->setWordWrap(true);
    desc->setStyleSheet(QStringLiteral("color: #6e6e73; font-size: 13px;"));
    root->addWidget(desc);

    m_list = new QListWidget(this);
    m_list->setAlternatingRowColors(true);
    m_list->setStyleSheet(QStringLiteral(
        "QListWidget { background: #ffffff; border: 1px solid #e4e4e9; border-radius: 10px; padding: 6px; font-size: 13px; color: #3a3a3c; }"
        "QListWidget::item { height: 36px; padding-left: 6px; border-radius: 6px; }"
        "QListWidget::item:selected { background: #e8f1ff; color: #1d1d1f; }"));
    root->addWidget(m_list, 1);

    QHBoxLayout *btns = new QHBoxLayout();
    QPushButton *newBtn = new QPushButton(QStringLiteral("➕ 新建待办"), this);
    QPushButton *editBtn = new QPushButton(QStringLiteral("📝 展开编辑"), this);
    QPushButton *delBtn = new QPushButton(QStringLiteral("🗑 删除选中"), this);
    QPushButton *showAllBtn = new QPushButton(QStringLiteral("👁 全部显示胶囊"), this);
    newBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: #007aff; color: white; border: 1px solid #007aff; border-radius: 8px; padding: 8px 14px; font-weight: 600; }"
        "QPushButton:hover { background-color: #0066d6; }"));
    newBtn->setCursor(Qt::PointingHandCursor);
    editBtn->setMinimumHeight(34);
    delBtn->setMinimumHeight(34);
    showAllBtn->setMinimumHeight(34);
    btns->addWidget(newBtn);
    btns->addWidget(editBtn);
    btns->addWidget(delBtn);
    btns->addWidget(showAllBtn);
    btns->addStretch(1);
    root->addLayout(btns);

    connect(newBtn, &QPushButton::clicked, this, &TodoPageWidget::onNewPaper);
    connect(editBtn, &QPushButton::clicked, this, &TodoPageWidget::onEditSelected);
    connect(delBtn, &QPushButton::clicked, this, &TodoPageWidget::onDeleteSelected);
    connect(showAllBtn, &QPushButton::clicked, this, &TodoPageWidget::onShowAll);
    connect(m_list, &QListWidget::itemChanged, this, &TodoPageWidget::onItemChanged);
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *it) {
        if (it && m_board)
            m_board->showEditor(it->data(Qt::UserRole).toString());
    });
    if (m_board) {
        connect(m_board, &TodoBoard::papersChanged, this, [this]() {
            QTimer::singleShot(0, this, &TodoPageWidget::refresh);
        });
    }
    refresh();
}

void TodoPageWidget::refresh()
{
    if (!m_board || !m_list)
        return;
    m_updating = true;
    m_list->clear();
    for (const TodoPaper &p : m_board->papers()) {
        int done = 0;
        int total = 0;
        for (const TodoItem &it : p.items) {
            if (it.text.trimmed().isEmpty())
                continue;
            ++total;
            if (it.done)
                ++done;
        }
        QString text = TodoBoard::displayTitle(p);
        text += QStringLiteral("    （已完成 %1 / 共 %2 条待办）").arg(done).arg(total);
        if (!p.capsuleVisible)
            text += QStringLiteral("    胶囊已隐藏");

        QListWidgetItem *item = new QListWidgetItem(text);
        item->setData(Qt::UserRole, p.id);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        item->setCheckState(p.capsuleVisible ? Qt::Checked : Qt::Unchecked);
        m_list->addItem(item);
    }
    m_updating = false;
}

void TodoPageWidget::onItemChanged(QListWidgetItem *item)
{
    if (m_updating || !item || !m_board)
        return;
    m_board->setCapsuleVisible(item->data(Qt::UserRole).toString(), item->checkState() == Qt::Checked);
}

void TodoPageWidget::onNewPaper()
{
    if (!m_board)
        return;
    const QString id = m_board->createPaper();
    m_board->showEditor(id);
    refresh();
}

void TodoPageWidget::onEditSelected()
{
    if (!m_board || !m_list)
        return;
    QListWidgetItem *item = m_list->currentItem();
    if (!item) {
        QMessageBox::information(this, QStringLiteral("提示"), QStringLiteral("请先在列表中选择一张待办。"));
        return;
    }
    m_board->showEditor(item->data(Qt::UserRole).toString());
}

void TodoPageWidget::onDeleteSelected()
{
    if (!m_board || !m_list)
        return;
    QListWidgetItem *item = m_list->currentItem();
    if (!item)
        return;
    const QString id = item->data(Qt::UserRole).toString();
    if (QMessageBox::question(this, QStringLiteral("确认"), QStringLiteral("确定要删除这张待办吗？")) != QMessageBox::Yes)
        return;
    m_board->deletePaper(id);
}

void TodoPageWidget::onShowAll()
{
    if (!m_board)
        return;
    const QList<TodoPaper> papers = m_board->papers();
    for (const TodoPaper &p : papers) {
        if (!p.capsuleVisible)
            m_board->setCapsuleVisible(p.id, true);
    }
}
