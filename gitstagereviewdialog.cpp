#include "gitstagereviewdialog.h"

#include "deepseekclient.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QHash>
#include <QHBoxLayout>
#include <QStringList>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLabel>
#include <QMessageBox>
#include <QPair>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

#include <memory>

namespace {
enum Col {
    ColCheck = 0,
    ColPath,
    ColStatus,
    ColRisk,
    ColReason,
    ColCount
};

QString normalizePathKey(QString path)
{
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (path.startsWith(QLatin1String("./")))
        path = path.mid(2);
    return path.trimmed();
}

QString stripMarkdownFences(QString text)
{
    text = text.trimmed();
    if (!text.startsWith(QStringLiteral("```")))
        return text;
    const int firstNl = text.indexOf(QLatin1Char('\n'));
    if (firstNl > 0)
        text = text.mid(firstNl + 1);
    if (text.endsWith(QStringLiteral("```")))
        text.chop(3);
    return text.trimmed();
}

QString extractJsonPayload(QString text)
{
    text = stripMarkdownFences(text);
    // Prefer object/array span if model added prose around JSON.
    const int obj = text.indexOf(QLatin1Char('{'));
    const int arr = text.indexOf(QLatin1Char('['));
    int start = -1;
    if (obj >= 0 && (arr < 0 || obj < arr))
        start = obj;
    else if (arr >= 0)
        start = arr;
    if (start < 0)
        return text;
    const int endObj = text.lastIndexOf(QLatin1Char('}'));
    const int endArr = text.lastIndexOf(QLatin1Char(']'));
    const int end = qMax(endObj, endArr);
    if (end > start)
        return text.mid(start, end - start + 1).trimmed();
    return text;
}

QString formatSize(qint64 bytes)
{
    if (bytes < 0)
        return QStringLiteral("?");
    if (bytes < 1024)
        return QStringLiteral("%1B").arg(bytes);
    if (bytes < 1024 * 1024)
        return QStringLiteral("%1KB").arg(bytes / 1024.0, 0, 'f', 1);
    return QStringLiteral("%1MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
}

QString classifySystemPrompt()
{
    return QStringLiteral(
        "你是 Git 暂存审查助手，判断每个未提交路径是否应该暂存并提交到远程仓库。\n"
        "不要假设项目类型；根据路径和 diff 自行判断（可能是 Qt/C++、Python、前端或混合仓库）。\n"
        "权限：使用者 > 你(AI) > 本地规则分类。规则分类（正常/可疑/危险）只是参考，你有权覆盖，"
        "包括对「危险/blocked」设 stage=true（将强制 git add -f）。\n"
        "判断原则：\n"
        "1) 看改动内容，不要只看扩展名。已跟踪源码是候选，不是自动通过。\n"
        "2) 同一功能的配套测试、前端、文档应一起 stage=true，不要因为「只是文档/测试」就拆掉。\n"
        "3) 下列情况 stage=false：密钥/token/.env/本机绝对路径、调试残留或临时实验、"
        "明显未完成且会破坏构建的 WIP、与当前主线无关的夹带改动、生成物/缓存/构建产物/日志。\n"
        "4) 构建产物、中间文件、本机配置、日志、密钥、.user、明显垃圾默认不提交。\n"
        "5) third_party 下为运行时依赖且体积合理的二进制（如 OpenSSL DLL）+ LICENSE/README 可提交；"
        "完整 SDK 解压树、超大缓存包通常不提交。\n"
        "6) 未跟踪的杂散数据（csv/日志/临时 txt）默认不提交；若明显是项目需要的资产可 stage=true。\n"
        "7) 对危险项：仅在确有提交必要时 stage=true，并在 reason 说明为何覆盖规则。\n"
        "8) 规则原因含「工程引用」的路径，表示该文件被 .qrc/.ui/.pro/.pri 引用，"
        "是工程实际使用的资源（图片、qml、字体等），即使命中忽略规则也应 stage=true。\n"
        "9) 「匹配忽略规则: !xxx」这类否定规则表示文件**未被忽略**，不要当作应忽略处理。\n"
        "10) `.workbuddy/` 等本地预览/沙箱目录是本机调试产物，默认 stage=false；"
        "不要因为里面有源码扩展名就建议提交。\n"
        "reason 必须基于 diff 说清为什么提交或不提交，禁止只写「源码文件，应提交」这种只看类型的套话。\n"
        "只输出 JSON，不要 Markdown，不要解释。格式：\n"
        "{\"files\":[{\"path\":\"相对路径\",\"stage\":true,\"reason\":\"一句话中文原因\"}]}\n"
        "必须为输入中的每个 path 给出一条；path 必须与输入完全一致。");
}

QString buildClassifyUserPromptFor(const QString &repoDir, const QVector<GitStageEntry> &entries)
{
    QStringList lines;
    lines << QStringLiteral("仓库：%1").arg(repoDir);
    const QString stat = GitStageGuard::collectDiffStat(repoDir);
    lines << QStringLiteral("【diff --stat】");
    lines << (stat.isEmpty() ? QStringLiteral("(无)") : stat);
    lines << QString();
    lines << QStringLiteral("待分类文件（必须每条都给 stage）。看 diff 内容，不要只看扩展名：");

    const QHash<QString, QString> diffs = GitStageGuard::collectPendingDiffs(repoDir, entries);

    for (const GitStageEntry &e : entries) {
        const QString key = normalizePathKey(e.path);
        lines << QStringLiteral("---");
        lines << QStringLiteral("path: %1").arg(e.path);
        lines << QStringLiteral("git: %1").arg(e.xyStatus);
        lines << QStringLiteral("规则分类: %1").arg(GitStageGuard::riskLabel(e.risk));
        lines << QStringLiteral("大小: %1").arg(formatSize(e.sizeBytes));
        lines << QStringLiteral("规则原因: %1")
                     .arg(e.reason.isEmpty() ? QStringLiteral("-") : e.reason);
        lines << QStringLiteral("diff:");
        const QString snippet = diffs.value(key);
        lines << (snippet.trimmed().isEmpty() ? QStringLiteral("(无)") : snippet);
    }
    lines << QStringLiteral("---");
    lines << QStringLiteral("请返回 JSON，决定每个 path 的 stage true/false。");
    return lines.join(QLatin1Char('\n'));
}
} // namespace

GitStageReviewDialog::GitStageReviewDialog(const QString &repoDir,
                                           const QVector<GitStageEntry> &entries,
                                           QWidget *parent)
    : QDialog(parent)
    , m_repoDir(repoDir)
    , m_entries(entries)
    , m_deepSeek(new DeepSeekClient(this))
{
    setWindowTitle(QStringLiteral("暂存审查"));
    resize(860, 520);

    auto *layout = new QVBoxLayout(this);

    m_lblSummary = new QLabel(this);
    m_lblSummary->setWordWrap(true);
    layout->addWidget(m_lblSummary);

    m_lblAiStatus = new QLabel(this);
    m_lblAiStatus->setWordWrap(true);
    m_lblAiStatus->setStyleSheet(QStringLiteral("color: #555;"));
    layout->addWidget(m_lblAiStatus);

    m_table = new QTableWidget(this);
    m_table->setColumnCount(ColCount);
    m_table->setHorizontalHeaderLabels(
        {QStringLiteral("暂存"), QStringLiteral("路径"), QStringLiteral("状态"),
         QStringLiteral("分类"), QStringLiteral("原因")});
    m_table->horizontalHeader()->setSectionResizeMode(ColPath, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(ColReason, QHeaderView::Stretch);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setRowCount(m_entries.size());

    for (int row = 0; row < m_entries.size(); ++row) {
        const GitStageEntry &e = m_entries.at(row);
        auto *checkItem = new QTableWidgetItem;
        // 用户与 AI 均可勾选「危险」项；规则默认不勾，但不锁定。
        checkItem->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        if (e.risk == GitStageRisk::Blocked || e.risk == GitStageRisk::Suspicious)
            checkItem->setCheckState(Qt::Unchecked);
        else
            checkItem->setCheckState(Qt::Checked);
        m_table->setItem(row, ColCheck, checkItem);
        m_table->setItem(row, ColPath, new QTableWidgetItem(e.path));
        m_table->setItem(row, ColStatus, new QTableWidgetItem(e.xyStatus));
        m_table->setItem(row, ColRisk, new QTableWidgetItem(GitStageGuard::riskLabel(e.risk)));
        m_table->setItem(row, ColReason, new QTableWidgetItem(e.reason));
    }

    layout->addWidget(m_table, 1);

    auto *quickRow = new QHBoxLayout;
    auto *btnNormal = new QPushButton(QStringLiteral("仅勾选正常"), this);
    auto *btnSafe = new QPushButton(QStringLiteral("勾选正常+可疑"), this);
    auto *btnNone = new QPushButton(QStringLiteral("全部不勾选"), this);
    m_btnDeepSeek = new QPushButton(QStringLiteral("DeepSeek 分类"), this);
    m_btnDeepSeek->setToolTip(
        QStringLiteral("让 DeepSeek 分类哪些应暂存提交；可覆盖规则「危险」项。"
                       "权限：使用者 > AI > 规则默认。"));
    quickRow->addWidget(btnNormal);
    quickRow->addWidget(btnSafe);
    quickRow->addWidget(btnNone);
    quickRow->addWidget(m_btnDeepSeek);
    quickRow->addStretch();
    layout->addLayout(quickRow);

    m_lblAutoIgnore = new QLabel(
        QStringLiteral("未勾选：确认后写入 .gitignore，避免这些文件继续出现在「未提交」里。"
                       "杂项扩展名 → *.ext；未跟踪的源码/图片 → 精确相对路径（不会写 *.cpp / *.png）；"
                       "无扩展名 → 相对路径+文件名；本地预览目录（.workbuddy/ 等）→ 整目录。"
                       "「工程引用」和「已跟踪的工程源码」未勾选只表示本次不提交，不写忽略。"
                       "「危险」默认不勾，但用户与 DeepSeek 可勾选并以 git add -f 强制暂存。"
                       "需要把已跟踪的忽略文件移出索引时，再勾选下方「从索引取消跟踪」。"),
        this);
    m_lblAutoIgnore->setWordWrap(true);
    layout->addWidget(m_lblAutoIgnore);

    m_chkUncacheBlocked = new QCheckBox(
        QStringLiteral("从索引取消跟踪：已跟踪且匹配忽略规则的路径 (git rm --cached，不删文件)"), this);
    m_chkUncacheBlocked->setChecked(false);
    m_chkUncacheBlocked->setToolTip(
        QStringLiteral("默认关闭。勾选后，对当前已在 Git 索引中、且匹配 .gitignore / 沙箱目录 / 无扩展名规则的文件执行 git rm --cached（不删文件）。平时靠 AI 审核勾选即可，不必每次取消跟踪。"));
    layout->addWidget(m_chkUncacheBlocked);

    auto *btnRow = new QHBoxLayout;
    btnRow->addStretch();
    auto *btnCancel = new QPushButton(QStringLiteral("取消"), this);
    m_btnOk = new QPushButton(QStringLiteral("确认暂存所选"), this);
    m_btnOk->setDefault(true);
    btnRow->addWidget(btnCancel);
    btnRow->addWidget(m_btnOk);
    layout->addLayout(btnRow);

    connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_btnOk, &QPushButton::clicked, this, &GitStageReviewDialog::onAcceptClicked);
    connect(btnNormal, &QPushButton::clicked, this, &GitStageReviewDialog::onSelectNormalOnly);
    connect(btnSafe, &QPushButton::clicked, this, &GitStageReviewDialog::onSelectAllSafe);
    connect(btnNone, &QPushButton::clicked, this, &GitStageReviewDialog::onSelectNone);
    connect(m_btnDeepSeek, &QPushButton::clicked, this, &GitStageReviewDialog::onDeepSeekClassifyClicked);
    connect(m_deepSeek, &DeepSeekClient::chatFinished, this,
            &GitStageReviewDialog::onDeepSeekClassifyFinished);
    connect(m_deepSeek, &DeepSeekClient::chatFailed, this,
            &GitStageReviewDialog::onDeepSeekClassifyFailed);
    connect(m_table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *) {
        rebuildSummary();
    });

    rebuildSummary();

    // Auto-classify when API key is already configured (non-interactive: fail quietly).
    if (!DeepSeekClient::apiKey().isEmpty()) {
        m_lblAiStatus->setText(QStringLiteral("DeepSeek：打开后将自动分类哪些文件应提交…"));
        QTimer::singleShot(0, this, [this]() { startDeepSeekClassify(false); });
    } else {
        m_lblAiStatus->setText(
            QStringLiteral("DeepSeek：未配置 API Key。可点「DeepSeek 分类」，或先在主界面「DeepSeek 设置」填写。"));
    }
}

void GitStageReviewDialog::rebuildSummary()
{
    int checked = 0;
    int blocked = 0;
    int suspicious = 0;
    int referenced = 0;
    for (int row = 0; row < m_entries.size(); ++row) {
        if (m_entries.at(row).risk == GitStageRisk::Blocked)
            ++blocked;
        else if (m_entries.at(row).risk == GitStageRisk::Suspicious)
            ++suspicious;
        if (m_entries.at(row).referenced)
            ++referenced;
        const QTableWidgetItem *item = m_table->item(row, ColCheck);
        if (item && item->checkState() == Qt::Checked)
            ++checked;
    }
    const QStringList ignorePatterns =
        GitStageGuard::suggestIgnorePatterns(pathsForIgnoreSuggestion(), true);
    QString summary =
        QStringLiteral("共 %1 项待处理：危险 %2（规则默认不勾，用户/AI 可勾选强制暂存），"
                       "可疑 %3（默认不勾），工程引用 %4，已勾选 %5。\n"
                       "将写入忽略规则：%6")
            .arg(m_entries.size())
            .arg(blocked)
            .arg(suspicious)
            .arg(referenced)
            .arg(checked)
            .arg(ignorePatterns.isEmpty() ? QStringLiteral("（无）")
                                          : ignorePatterns.join(QLatin1String(", ")));
    if (m_aiApplied)
        summary += QStringLiteral("\n勾选已按 DeepSeek 建议调整（可再手动改；使用者权限最高）。");
    m_lblSummary->setText(summary);
}

QStringList GitStageReviewDialog::pathsForIgnoreSuggestion() const
{
    QStringList paths;
    for (int row = 0; row < m_entries.size(); ++row) {
        const GitStageEntry &e = m_entries.at(row);
        const QTableWidgetItem *item = m_table->item(row, ColCheck);
        const bool checked = item && item->checkState() == Qt::Checked;
        // 已勾选 = 用户/AI 要提交，不要写入 ignore。
        if (checked)
            continue;
        if (!GitStageGuard::shouldSuggestIgnore(e))
            continue;
        paths << e.path;
    }
    return paths;
}

void GitStageReviewDialog::setDeepSeekBusy(bool busy)
{
    if (m_btnDeepSeek) {
        m_btnDeepSeek->setEnabled(!busy);
        m_btnDeepSeek->setText(busy ? QStringLiteral("DeepSeek 分类中…")
                                    : QStringLiteral("DeepSeek 分类"));
    }
}

void GitStageReviewDialog::onDeepSeekClassifyClicked()
{
    startDeepSeekClassify(true);
}

void GitStageReviewDialog::startDeepSeekClassify(bool interactive)
{
    if (!m_deepSeek)
        return;
    if (m_deepSeek->isBusy() || m_collectingPrompt) {
        if (interactive) {
            QMessageBox::information(this, QStringLiteral("DeepSeek"),
                                     QStringLiteral("已有请求进行中，请稍候。"));
        }
        return;
    }
    if (DeepSeekClient::apiKey().isEmpty()) {
        if (interactive) {
            QMessageBox::warning(
                this, QStringLiteral("DeepSeek"),
                QStringLiteral("未配置 DeepSeek API Key。\n请先在主界面 Git 区点击「DeepSeek 设置」。"));
        }
        m_lblAiStatus->setText(QStringLiteral("DeepSeek：未配置 API Key。"));
        return;
    }
    if (m_entries.isEmpty()) {
        if (interactive) {
            QMessageBox::information(this, QStringLiteral("DeepSeek"),
                                     QStringLiteral("没有待分类的路径。"));
        }
        return;
    }

    m_classifyInteractive = interactive;
    m_collectingPrompt = true;
    setDeepSeekBusy(true);
    if (m_btnOk)
        m_btnOk->setEnabled(false);
    m_lblAiStatus->setText(QStringLiteral("DeepSeek：正在收集 diff…"));

    const QString repoDir = m_repoDir;
    const QVector<GitStageEntry> entries = m_entries;
    auto prompt = std::make_shared<QString>();
    auto *thread = QThread::create([repoDir, entries, prompt]() {
        *prompt = buildClassifyUserPromptFor(repoDir, entries);
    });
    if (!thread) {
        sendClassifyRequest(buildClassifyUserPromptFor(repoDir, entries));
        return;
    }
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    connect(thread, &QThread::finished, this, [this, prompt]() {
        sendClassifyRequest(*prompt);
    });
    thread->start();
}

void GitStageReviewDialog::sendClassifyRequest(const QString &userPrompt)
{
    m_collectingPrompt = false;
    if (m_btnOk)
        m_btnOk->setEnabled(true);
    if (!m_deepSeek) {
        setDeepSeekBusy(false);
        return;
    }
    m_lblAiStatus->setText(QStringLiteral("DeepSeek：正在分类哪些文件应提交…"));
    m_deepSeek->chat(classifySystemPrompt(), userPrompt);
}

bool GitStageReviewDialog::applyDeepSeekClassification(const QString &content, QString *errorOut)
{
    const QByteArray raw = extractJsonPayload(content).toUtf8();
    QJsonParseError pe{};
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &pe);
    if (pe.error != QJsonParseError::NoError || doc.isNull()) {
        if (errorOut)
            *errorOut = QStringLiteral("无法解析 JSON：%1").arg(pe.errorString());
        return false;
    }

    QJsonArray files;
    if (doc.isArray()) {
        files = doc.array();
    } else if (doc.isObject()) {
        const QJsonObject obj = doc.object();
        if (obj.value(QStringLiteral("files")).isArray())
            files = obj.value(QStringLiteral("files")).toArray();
        else if (obj.value(QStringLiteral("items")).isArray())
            files = obj.value(QStringLiteral("items")).toArray();
        else {
            if (errorOut)
                *errorOut = QStringLiteral("JSON 中缺少 files 数组。");
            return false;
        }
    } else {
        if (errorOut)
            *errorOut = QStringLiteral("JSON 根类型无效。");
        return false;
    }

    QHash<QString, QPair<bool, QString>> decisions;
    for (const QJsonValue &v : files) {
        if (!v.isObject())
            continue;
        const QJsonObject o = v.toObject();
        const QString path = normalizePathKey(o.value(QStringLiteral("path")).toString());
        if (path.isEmpty())
            continue;
        bool stage = false;
        if (o.contains(QStringLiteral("stage"))) {
            const QJsonValue sv = o.value(QStringLiteral("stage"));
            if (sv.isBool())
                stage = sv.toBool();
            else
                stage = QString::compare(sv.toString(), QStringLiteral("true"), Qt::CaseInsensitive) == 0
                    || sv.toString() == QStringLiteral("1")
                    || QString::compare(sv.toString(), QStringLiteral("yes"), Qt::CaseInsensitive) == 0;
        } else if (o.contains(QStringLiteral("commit"))) {
            stage = o.value(QStringLiteral("commit")).toBool();
        } else if (o.contains(QStringLiteral("should_stage"))) {
            stage = o.value(QStringLiteral("should_stage")).toBool();
        }
        const QString reason = o.value(QStringLiteral("reason")).toString().trimmed();
        decisions.insert(path, qMakePair(stage, reason));
    }

    if (decisions.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("模型未返回任何有效 path 决策。");
        return false;
    }

    int applied = 0;
    int stageCount = 0;
    int overrideBlocked = 0;
    m_table->blockSignals(true);
    for (int row = 0; row < m_entries.size(); ++row) {
        const GitStageEntry &e = m_entries.at(row);
        QTableWidgetItem *check = m_table->item(row, ColCheck);
        QTableWidgetItem *reasonItem = m_table->item(row, ColReason);
        if (!check)
            continue;

        const QString key = normalizePathKey(e.path);
        if (!decisions.contains(key))
            continue;

        const auto decision = decisions.value(key);
        check->setCheckState(decision.first ? Qt::Checked : Qt::Unchecked);
        if (decision.first) {
            ++stageCount;
            if (e.risk == GitStageRisk::Blocked)
                ++overrideBlocked;
        }
        if (reasonItem) {
            QString aiReason = decision.second.isEmpty()
                ? (decision.first ? QStringLiteral("建议提交") : QStringLiteral("建议不提交"))
                : decision.second;
            if (e.risk == GitStageRisk::Blocked && decision.first)
                aiReason = QStringLiteral("覆盖危险规则 · %1").arg(aiReason);
            reasonItem->setText(QStringLiteral("[AI] %1").arg(aiReason));
        }
        ++applied;
    }
    m_table->blockSignals(false);

    if (applied == 0) {
        if (errorOut)
            *errorOut = QStringLiteral("返回的 path 与列表对不上。");
        return false;
    }

    m_aiApplied = true;
    rebuildSummary();
    QString status =
        QStringLiteral("DeepSeek：已应用分类（匹配 %1/%2，建议勾选 %3）")
            .arg(applied)
            .arg(m_entries.size())
            .arg(stageCount);
    if (overrideBlocked > 0)
        status += QStringLiteral("，其中覆盖危险 %1 项").arg(overrideBlocked);
    status += QStringLiteral("。可手动改勾选（使用者权限最高）。");
    m_lblAiStatus->setText(status);
    return true;
}

void GitStageReviewDialog::onDeepSeekClassifyFinished(const QString &content)
{
    setDeepSeekBusy(false);
    const bool interactive = m_classifyInteractive;
    m_classifyInteractive = false;
    QString err;
    if (!applyDeepSeekClassification(content, &err)) {
        m_lblAiStatus->setText(QStringLiteral("DeepSeek：分类结果解析失败 — %1").arg(err));
        if (interactive) {
            QMessageBox::warning(this, QStringLiteral("DeepSeek 分类"),
                                 QStringLiteral("无法应用分类结果：\n%1\n\n已保留规则默认勾选。")
                                     .arg(err));
        }
    }
}

void GitStageReviewDialog::onDeepSeekClassifyFailed(const QString &error)
{
    setDeepSeekBusy(false);
    const bool interactive = m_classifyInteractive;
    m_classifyInteractive = false;
    m_lblAiStatus->setText(QStringLiteral("DeepSeek：分类失败 — %1").arg(error));
    if (interactive) {
        QMessageBox::warning(this, QStringLiteral("DeepSeek 分类"),
                             QStringLiteral("分类失败：\n%1").arg(error));
    }
}

void GitStageReviewDialog::onSelectNormalOnly()
{
    m_table->blockSignals(true);
    for (int row = 0; row < m_entries.size(); ++row) {
        QTableWidgetItem *item = m_table->item(row, ColCheck);
        if (!item)
            continue;
        item->setCheckState(m_entries.at(row).risk == GitStageRisk::Normal ? Qt::Checked
                                                                           : Qt::Unchecked);
    }
    m_table->blockSignals(false);
    m_aiApplied = false;
    rebuildSummary();
}

void GitStageReviewDialog::onSelectAllSafe()
{
    m_table->blockSignals(true);
    for (int row = 0; row < m_entries.size(); ++row) {
        QTableWidgetItem *item = m_table->item(row, ColCheck);
        if (!item)
            continue;
        // 「安全」快捷：勾选正常+可疑，危险仍不勾（可用 AI/手动覆盖）。
        item->setCheckState(m_entries.at(row).risk == GitStageRisk::Blocked ? Qt::Unchecked
                                                                            : Qt::Checked);
    }
    m_table->blockSignals(false);
    m_aiApplied = false;
    rebuildSummary();
}

void GitStageReviewDialog::onSelectNone()
{
    m_table->blockSignals(true);
    for (int row = 0; row < m_entries.size(); ++row) {
        QTableWidgetItem *item = m_table->item(row, ColCheck);
        if (!item)
            continue;
        item->setCheckState(Qt::Unchecked);
    }
    m_table->blockSignals(false);
    m_aiApplied = false;
    rebuildSummary();
}

void GitStageReviewDialog::onAcceptClicked()
{
    m_selectedPaths.clear();
    m_blockedTrackedPaths.clear();

    QStringList forcePaths;
    for (int row = 0; row < m_entries.size(); ++row) {
        const GitStageEntry &e = m_entries.at(row);
        const QTableWidgetItem *item = m_table->item(row, ColCheck);
        const bool checked = item && item->checkState() == Qt::Checked;

        // 未勾选的已跟踪危险/沙箱项：rm --cached。已勾选表示要保留/强制暂存。
        if (!e.untracked && !checked
            && (e.risk == GitStageRisk::Blocked || GitStageGuard::isLocalSandboxPath(e.path)))
            m_blockedTrackedPaths << e.path;

        if (!checked)
            continue;

        m_selectedPaths << e.path;
        // Use the classification from collectPending. Do NOT call isBlockedPath
        // per row — that spawns git check-ignore once per file and freezes
        // STM32 / HAL trees with hundreds of paths.
        if (e.risk == GitStageRisk::Blocked)
            forcePaths << e.path;
    }

    // Always learn ignore rules from unchecked file types.
    m_ignorePatterns = GitStageGuard::suggestIgnorePatterns(pathsForIgnoreSuggestion(), true);
    m_appendIgnore = !m_ignorePatterns.isEmpty();
    m_uncacheBlocked = m_chkUncacheBlocked && m_chkUncacheBlocked->isChecked();

    if (m_selectedPaths.isEmpty() && !m_appendIgnore && !m_uncacheBlocked) {
        QMessageBox::information(this, QStringLiteral("暂存审查"),
                                 QStringLiteral("未勾选任何路径，也没有可写入的忽略规则 / 索引移除操作。"));
        return;
    }

    if (!forcePaths.isEmpty()) {
        QString listed = forcePaths.mid(0, 40).join(QLatin1Char('\n'));
        if (forcePaths.size() > 40)
            listed += QStringLiteral("\n…还有 %1 个").arg(forcePaths.size() - 40);
        const QMessageBox::StandardButton reply = QMessageBox::question(
            this, QStringLiteral("强制暂存危险路径"),
            QStringLiteral("以下路径规则上为「危险」（匹配忽略规则等），但用户/AI 已勾选，"
                           "将使用 git add -f 强制暂存：\n\n%1\n\n是否继续？")
                .arg(listed),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
        if (reply != QMessageBox::Yes)
            return;
    }

    if (m_appendIgnore) {
        const QMessageBox::StandardButton reply = QMessageBox::question(
            this, QStringLiteral("写入 .gitignore"),
            QStringLiteral("以下忽略规则将追加到 .gitignore，未勾选文件将不再出现在「未提交」列表中：\n\n%1\n\n是否继续？")
                .arg(m_ignorePatterns.join(QLatin1Char('\n'))),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
        if (reply != QMessageBox::Yes) {
            m_appendIgnore = false;
            m_ignorePatterns.clear();
            if (m_selectedPaths.isEmpty() && !m_uncacheBlocked)
                return;
        }
    }

    accept();
}
