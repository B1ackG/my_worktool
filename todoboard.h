#ifndef TODOBOARD_H
#define TODOBOARD_H

#include <QObject>
#include <QWidget>
#include <QList>
#include <QHash>
#include <QString>
#include <QTimer>
#include <QPoint>
#include <QRect>
#include <QDate>

class QCheckBox;
class QEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QScrollArea;
class QToolButton;

// 单条待办（每条待办在桌面右侧对应一个胶囊）
struct TodoItem {
    QString id;
    QString text;
    bool done = false;
    qint64 doneAt = 0; // 完成时间（毫秒时间戳），用于“今天完成沉底淡化，跨天自动隐藏”
};

// 一张待办清单（对应 PaperTodo 的一张纸片，也是弹出编辑窗口的内容）
struct TodoPaper {
    QString id;
    QString title;
    QList<TodoItem> items;
    bool capsuleVisible = true; // 是否在桌面右侧显示这张清单的所有待办胶囊
    int editorX = -1;
    int editorY = -1;
};

class TodoBoard;

// 桌面右侧贴边胶囊：每条待办一个胶囊，始终置顶、不抢焦点，直接显示待办内容
class TodoCapsule : public QWidget
{
    Q_OBJECT
public:
    TodoCapsule(const QString &itemId, const QString &paperId, TodoBoard *board, QWidget *parent = nullptr);

    QString itemId() const { return m_itemId; }
    QString paperId() const { return m_paperId; }
    void setContent(const QString &text, bool done, const QString &paperTitle);

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    QRect iconHitRect() const;

    QString m_itemId;
    QString m_paperId;
    TodoBoard *m_board = nullptr;
    QString m_text;
    QString m_paperTitle;
    bool m_done = false;
    bool m_hover = false;
    bool m_iconHover = false;
};

// 桌面右侧“添加待办”入口胶囊：始终贴边显示，点击弹出快捷输入框，方便随时记一条待办
class TodoAddCapsule : public QWidget
{
    Q_OBJECT
public:
    explicit TodoAddCapsule(TodoBoard *board, QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    TodoBoard *m_board = nullptr;
    bool m_hover = false;
};

// 快捷添加待办弹出卡片：输入内容回车即保存，可连续添加多条
class TodoQuickAddCard : public QWidget
{
    Q_OBJECT
public:
    explicit TodoQuickAddCard(TodoBoard *board, QWidget *parent = nullptr);

    void openFor(const QString &paperTitle);
    void focusInput();

protected:
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private slots:
    void submit();

private:
    TodoBoard *m_board = nullptr;
    QLabel *m_titleLabel = nullptr;
    QLabel *m_targetLabel = nullptr;
    QLineEdit *m_edit = nullptr;
    QLabel *m_hintLabel = nullptr;
};

// 弹出编辑窗口（无边框卡片，按住顶部可自由拖动，位置记忆）
class TodoPaperWindow : public QWidget
{
    Q_OBJECT
public:
    TodoPaperWindow(const QString &paperId, TodoBoard *board, QWidget *parent = nullptr);

    QString paperId() const { return m_paperId; }
    void refreshFromModel();
    void focusRow(int index);
    void focusItem(const QString &itemId);

protected:
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void moveEvent(QMoveEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct RowWidgets {
        QCheckBox *check = nullptr;
        QLineEdit *edit = nullptr;
        QToolButton *del = nullptr;
    };

    void rebuildRows(int focusIndex = -1);
    QWidget *createRow(int index);
    void applyRowStyle(QLineEdit *edit, bool done);

    QString m_paperId;
    TodoBoard *m_board = nullptr;
    QString m_source; // 变更来源标识，避免自己触发的刷新打断输入
    QWidget *m_titleBar = nullptr;
    QLabel *m_dragLabel = nullptr;
    QLineEdit *m_titleEdit = nullptr;
    QScrollArea *m_scroll = nullptr;
    QList<RowWidgets> m_rows;
    bool m_dragging = false;
    QPoint m_dragOffset;
};

// 待办管理器：数据、持久化、胶囊/编辑窗口的生命周期与布局
class TodoBoard : public QObject
{
    Q_OBJECT
public:
    explicit TodoBoard(QObject *parent = nullptr);
    ~TodoBoard() override;

    const QList<TodoPaper> &papers() const { return m_papers; }
    const TodoPaper *paper(const QString &id) const;
    bool findItem(const QString &itemId, QString *paperId = nullptr, int *index = nullptr) const;

    static QString displayTitle(const TodoPaper &paper);

    QString createPaper(const QString &title = QString());
    void deletePaper(const QString &id);
    void setPaperTitle(const QString &id, const QString &title, const QString &source = QString());
    void setCapsuleVisible(const QString &id, bool visible);

    void setItemDone(const QString &paperId, int index, bool done, const QString &source = QString());
    void setItemDoneById(const QString &itemId, bool done, const QString &source = QString());
    void setItemText(const QString &paperId, int index, const QString &text, const QString &source = QString());
    void insertItem(const QString &paperId, int index, const QString &text = QString());
    void removeItem(const QString &paperId, int index);
    void removeItemById(const QString &itemId);

    void showEditor(const QString &paperId, const QString &focusItemId = QString());
    void hideEditor(const QString &paperId);
    void toggleEditor(const QString &paperId);
    void setEditorPosition(const QString &paperId, int x, int y);

    // 右侧“添加待办”入口与快捷输入卡片
    void toggleQuickAdd();
    void openQuickAdd();
    void hideQuickAdd();
    void submitQuickAdd(const QString &text);
    QString quickAddPaperId() const;

signals:
    void papersChanged();

private slots:
    void saveNow();

private:
    TodoPaper *findPaper(const QString &id);
    const TodoPaper *findPaper(const QString &id) const;
    void load();
    void scheduleSave();
    void afterMutation(const QString &paperId, const QString &source);
    void syncCapsules();
    void layoutCapsules();
    QRect primaryAvail() const;

    QList<TodoPaper> m_papers;
    QHash<QString, TodoCapsule *> m_capsules; // itemId -> 胶囊
    QHash<QString, TodoPaperWindow *> m_windows; // paperId -> 编辑窗口
    TodoAddCapsule *m_addCapsule = nullptr;
    TodoQuickAddCard *m_quickAdd = nullptr;
    QDate m_lastDay;
    QTimer m_saveTimer;
    QTimer m_dayTimer;
};

// “生活办公”里的待办管理页
class TodoPageWidget : public QWidget
{
    Q_OBJECT
public:
    explicit TodoPageWidget(TodoBoard *board, QWidget *parent = nullptr);

private slots:
    void refresh();
    void onItemChanged(QListWidgetItem *item);
    void onNewPaper();
    void onEditSelected();
    void onDeleteSelected();
    void onShowAll();

private:
    TodoBoard *m_board = nullptr;
    QListWidget *m_list = nullptr;
    bool m_updating = false;
};

#endif // TODOBOARD_H
