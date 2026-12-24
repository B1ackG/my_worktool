#include "restoverlay.h"

#include <QVBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QKeyEvent>
#include <QCloseEvent>
#include <QShowEvent>
#include <QMouseEvent>
#include <QGuiApplication>
#include <QScreen>
#include <QDateTime>

// ===================== RestOverlay =====================

RestOverlay::RestOverlay(QWidget *parent) : QWidget(parent)
{
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_QuitOnClose, false);
    setFocusPolicy(Qt::StrongFocus);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(48, 40, 48, 40);
    root->setSpacing(18);
    root->addStretch(1);

    m_iconLabel = new QLabel(this);
    m_iconLabel->setAlignment(Qt::AlignCenter);
    m_iconLabel->setStyleSheet(QStringLiteral("font-size: 72px; background: transparent;"));
    root->addWidget(m_iconLabel);

    m_titleLabel = new QLabel(this);
    m_titleLabel->setAlignment(Qt::AlignCenter);
    m_titleLabel->setStyleSheet(QStringLiteral("font-size: 34px; font-weight: 700; color: #ffffff; background: transparent;"));
    root->addWidget(m_titleLabel);

    m_msgLabel = new QLabel(this);
    m_msgLabel->setAlignment(Qt::AlignCenter);
    m_msgLabel->setWordWrap(true);
    m_msgLabel->setStyleSheet(QStringLiteral("font-size: 17px; color: #cbd5e1; background: transparent;"));
    root->addWidget(m_msgLabel);

    m_countdownLabel = new QLabel(this);
    m_countdownLabel->setAlignment(Qt::AlignCenter);
    m_countdownLabel->setStyleSheet(QStringLiteral("font-size: 52px; font-weight: 700; color: #38bdf8; background: transparent;"));
    root->addWidget(m_countdownLabel);

    m_progress = new QProgressBar(this);
    m_progress->setTextVisible(false);
    m_progress->setFixedSize(420, 10);
    m_progress->setStyleSheet(QStringLiteral(
        "QProgressBar { background-color: rgba(255,255,255,0.14); border: none; border-radius: 5px; }"
        "QProgressBar::chunk { background-color: #38bdf8; border-radius: 5px; }"));
    root->addWidget(m_progress, 0, Qt::AlignHCenter);

    m_subLabel = new QLabel(this);
    m_subLabel->setAlignment(Qt::AlignCenter);
    m_subLabel->setWordWrap(true);
    m_subLabel->setStyleSheet(QStringLiteral("font-size: 14px; color: #94a3b8; background: transparent;"));
    root->addWidget(m_subLabel);

    m_postponeBtn = new QPushButton(this);
    m_postponeBtn->setMinimumWidth(280);
    m_postponeBtn->setMinimumHeight(46);
    m_postponeBtn->setCursor(Qt::PointingHandCursor);
    m_postponeBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: rgba(255,255,255,0.10); color: #ffffff; border: 1px solid rgba(255,255,255,0.28);"
        " border-radius: 10px; padding: 10px 24px; font-size: 15px; }"
        "QPushButton:hover { background-color: rgba(255,255,255,0.20); }"
        "QPushButton:pressed { background-color: rgba(255,255,255,0.28); }"));
    root->addWidget(m_postponeBtn, 0, Qt::AlignHCenter);
    connect(m_postponeBtn, &QPushButton::clicked, this, &RestOverlay::postponeRequested);

    root->addStretch(1);

    m_timer = new QTimer(this);
    m_timer->setInterval(200);
    connect(m_timer, &QTimer::timeout, this, &RestOverlay::onTick);

    m_topTimer = new QTimer(this);
    m_topTimer->setInterval(800);
    connect(m_topTimer, &QTimer::timeout, this, [this]() {
        if (m_active && isVisible())
            raise();
    });
}

void RestOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    QLinearGradient g(0, 0, 0, height());
    g.setColorAt(0.0, QColor("#0f172a"));
    g.setColorAt(1.0, QColor("#020617"));
    p.fillRect(rect(), g);
}

void RestOverlay::applyGeometry()
{
    QRect r;
    const QList<QScreen *> screens = QGuiApplication::screens();
    for (QScreen *s : screens) {
        if (s)
            r = r.united(s->geometry());
    }
    if (r.isEmpty())
        r = QRect(0, 0, 1280, 720);
    setGeometry(r);
}

void RestOverlay::refreshPostponeButton()
{
    const bool canPostpone = (m_postponeLeft > 0);
    m_postponeBtn->setVisible(canPostpone);
    if (canPostpone) {
        m_postponeBtn->setText(QStringLiteral("%1（剩余 %2 次）").arg(m_postponeText).arg(m_postponeLeft));
    }
}

void RestOverlay::updateCountdownText()
{
    const int secs = static_cast<int>((m_remainingMs + 999) / 1000);
    m_countdownLabel->setText(QStringLiteral("%1:%2")
                                  .arg(secs / 60, 2, 10, QChar('0'))
                                  .arg(secs % 60, 2, 10, QChar('0')));
}

void RestOverlay::startRest(const QString &icon, const QString &title, const QString &message,
                            int seconds, int postponeLeft, const QString &postponeText)
{
    m_mode = RestCountdown;
    m_total = qMax(1, seconds);
    m_postponeLeft = postponeLeft;
    m_postponeText = postponeText.isEmpty() ? QStringLiteral("推迟 5 分钟") : postponeText;

    m_iconLabel->setText(icon);
    m_titleLabel->setText(title);
    m_msgLabel->setText(message);
    m_subLabel->setText(QStringLiteral("休息倒计时结束后自动恢复，休息期间请离开屏幕。"));
    m_countdownLabel->show();
    m_progress->show();
    m_progress->setRange(0, m_total * 1000);

    refreshPostponeButton();

    m_endMs = QDateTime::currentMSecsSinceEpoch() + static_cast<qint64>(m_total) * 1000;
    m_remainingMs = static_cast<qint64>(m_total) * 1000;
    m_progress->setValue(m_total * 1000);
    updateCountdownText();

    m_active = true;
    applyGeometry();
    show();
    raise();
    activateWindow();
    setFocus();
    m_timer->start();
    m_topTimer->start();
}

void RestOverlay::startBlock(const QString &icon, const QString &title, const QString &message,
                             const QString &subMessage, int postponeLeft, const QString &postponeText)
{
    m_mode = PersistentBlock;
    m_total = 0;
    m_endMs = 0;
    m_remainingMs = 0;
    m_postponeLeft = postponeLeft;
    m_postponeText = postponeText.isEmpty() ? QStringLiteral("推迟 5 分钟") : postponeText;

    m_iconLabel->setText(icon);
    m_titleLabel->setText(title);
    m_msgLabel->setText(message);
    m_subLabel->setText(subMessage);
    m_countdownLabel->hide();
    m_progress->hide();

    refreshPostponeButton();

    m_timer->stop();
    m_active = true;
    applyGeometry();
    show();
    raise();
    activateWindow();
    setFocus();
    m_topTimer->start();
}

void RestOverlay::setBlockSubMessage(const QString &text)
{
    if (m_subLabel && m_subLabel->text() != text)
        m_subLabel->setText(text);
}

void RestOverlay::stop()
{
    m_active = false;
    if (m_timer)
        m_timer->stop();
    if (m_topTimer)
        m_topTimer->stop();
    hide();
}

void RestOverlay::onTick()
{
    if (m_mode != RestCountdown)
        return;
    m_remainingMs = m_endMs - QDateTime::currentMSecsSinceEpoch();
    if (m_remainingMs <= 0) {
        m_remainingMs = 0;
        updateCountdownText();
        m_timer->stop();
        m_topTimer->stop();
        m_active = false;
        hide();
        emit restFinished();
        return;
    }
    m_progress->setValue(static_cast<int>(m_remainingMs));
    updateCountdownText();
}

void RestOverlay::closeEvent(QCloseEvent *event)
{
    if (m_active) {
        event->ignore();
        return;
    }
    QWidget::closeEvent(event);
}

void RestOverlay::keyPressEvent(QKeyEvent *event)
{
    // 吞掉 Esc / 回车等按键，避免误关闭遮罩
    event->accept();
}

void RestOverlay::showEvent(QShowEvent *event)
{
    applyGeometry();
    QWidget::showEvent(event);
}

// ===================== ReminderToast =====================

ReminderToast::ReminderToast(QWidget *parent) : QWidget(parent)
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setFixedSize(400, 132);

    m_timer = new QTimer(this);
    m_timer->setInterval(1000);
    connect(m_timer, &QTimer::timeout, this, &ReminderToast::onTick);
}

void ReminderToast::reposition()
{
    QScreen *scr = QGuiApplication::primaryScreen();
    if (!scr) {
        move(40, 40);
        return;
    }
    const QRect avail = scr->availableGeometry();
    move(avail.right() - width() - 16, avail.top() + 16);
}

void ReminderToast::showMessage(const QString &icon, const QString &title, const QString &message, int seconds)
{
    m_icon = icon;
    m_title = title;
    m_message = message;
    m_total = qMax(1, seconds);
    m_remaining = m_total;
    m_active = true;
    reposition();
    show();
    raise();
    update();
    m_timer->start();
}

void ReminderToast::finish()
{
    if (!m_active)
        return;
    m_timer->stop();
    m_active = false;
    hide();
    emit finished();
}

void ReminderToast::onTick()
{
    --m_remaining;
    if (m_remaining <= 0) {
        finish();
        return;
    }
    update();
}

void ReminderToast::mousePressEvent(QMouseEvent *event)
{
    Q_UNUSED(event);
    finish();
}

void ReminderToast::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
    QPainterPath bg;
    bg.addRoundedRect(r, 14, 14);
    p.fillPath(bg, QColor(28, 28, 30, 242));
    p.setPen(QPen(QColor(255, 255, 255, 36), 1));
    p.drawPath(bg);

    QFont iconFont = font();
    iconFont.setPixelSize(26);
    p.setFont(iconFont);
    p.setPen(Qt::white);
    p.drawText(QRectF(16, 14, 40, 40), Qt::AlignCenter, m_icon);

    QFont titleFont = font();
    titleFont.setPixelSize(16);
    titleFont.setBold(true);
    p.setFont(titleFont);
    p.setPen(QColor("#ffffff"));
    p.drawText(QRectF(62, 14, width() - 130, 24), Qt::AlignLeft | Qt::AlignVCenter, m_title);

    QFont smallFont = font();
    smallFont.setPixelSize(12);
    p.setFont(smallFont);
    p.setPen(QColor("#8e8e93"));
    p.drawText(QRectF(width() - 62, 14, 48, 24), Qt::AlignRight | Qt::AlignVCenter,
               QStringLiteral("%1s").arg(m_remaining));

    QFont msgFont = font();
    msgFont.setPixelSize(13);
    p.setFont(msgFont);
    p.setPen(QColor("#e5e5ea"));
    p.drawText(QRectF(62, 44, width() - 80, 62), Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, m_message);

    // 底部剩余时间进度条
    const double ratio = (m_total > 0) ? (double(m_remaining) / double(m_total)) : 0.0;
    const QRectF track(16, height() - 12, width() - 32, 3);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 30));
    p.drawRoundedRect(track, 1.5, 1.5);
    QRectF fill = track;
    fill.setWidth(track.width() * qBound(0.0, ratio, 1.0));
    p.setBrush(QColor("#0a84ff"));
    p.drawRoundedRect(fill, 1.5, 1.5);
}
