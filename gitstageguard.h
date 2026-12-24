#ifndef GITSTAGEGUARD_H
#define GITSTAGEGUARD_H

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

enum class GitStageRisk {
    Normal = 0,
    Suspicious = 1,
    Blocked = 2
};

struct GitStageEntry {
    QString path;
    QString xyStatus;
    GitStageRisk risk = GitStageRisk::Normal;
    QString reason;
    bool untracked = false;
    bool referenced = false; ///< 被 .qrc/.ui/.pro/.pri 引用（工程资产）
    qint64 sizeBytes = -1;
};

class GitStageGuard
{
public:
    static QVector<GitStageEntry> collectPending(const QString &repoDir, QString *error = nullptr);

    /**
     * True if path matches repo ignore rules (.gitignore / exclude), even when already tracked.
     * Uses: git check-ignore --no-index
     */
    static bool isBlockedPath(const QString &repoDir, const QString &path, QString *reason = nullptr);

    /** Batch variant; keys of the returned map are ignored paths, values are reason text. */
    static QHash<QString, QString> ignoredPathReasons(const QString &repoDir,
                                                      const QStringList &paths);

    static bool isSuspiciousUntracked(const QString &path, qint64 sizeBytes, QString *reason = nullptr);

    /** True if path has no extension and is not on the keep-list (Makefile/LICENSE/…). */
    static bool isExtensionLessDangerous(const QString &path, QString *reason = nullptr);

    /**
     * Local preview/sandbox trees that should not be committed (currently .workbuddy/).
     * Unchecked paths under these dirs write a directory ignore rule, not *.cpp.
     */
    static bool isLocalSandboxPath(const QString &path);

    /**
     * Whether an unchecked staging-review entry should produce a .gitignore rule.
     * Tracked project source/assets are skipped (this commit only); untracked leftovers,
     * sandbox dirs, extension-less binaries, and deploy/log dirs are included.
     */
    static bool shouldSuggestIgnore(const GitStageEntry &entry);

    static GitStageRisk classify(const QString &repoDir, const QString &path, bool untracked,
                                 qint64 sizeBytes, QString *reason = nullptr);

    /**
     * Suggest .gitignore patterns for the given paths.
     * When skipSourceLike is true, source/project and image/media/font extensions
     * never become a global *.ext (that would hide real project files); they use the
     * exact relative path instead. Sandbox/backup/log dirs collapse to a directory rule.
     * Extension-less paths use exact relative path + basename
     * (avoid dir-star plus negation, which re-includes other globs).
     */
    static QStringList suggestIgnorePatterns(const QStringList &paths, bool skipSourceLike = true);

    /** True for extensions that should not be auto-ignored as a glob (e.g. cpp, h, pro). */
    static bool isSourceLikeExtension(const QString &extensionLower);

    /** Append missing patterns to repoDir/.gitignore. Returns true if file changed. */
    static bool appendIgnorePatterns(const QString &repoDir, const QStringList &patterns,
                                     QString *error = nullptr);

    /** Tracked files that match ignore rules (--no-index); candidates for git rm --cached. */
    static QStringList trackedIgnoredPaths(const QString &repoDir);

    /**
     * `git add -f` via --pathspec-from-file (avoids Windows argv length limits).
     * Falls back to chunked `git add -f --` if the Git version is too old.
     */
    static bool addForced(const QString &repoDir, const QStringList &paths, QString *error = nullptr);

    /** `git rm -r --cached` for the given paths, same stdin pathspec strategy. */
    static bool removeCached(const QString &repoDir, const QStringList &paths, QString *error = nullptr);

    /**
     * Assets referenced by .qrc / .ui / .pro / .pri, keyed by lower-cased repo-relative path.
     * Values hold the referencing file (e.g. "res.qrc") for the reason text.
     */
    static QHash<QString, QString> referencedAssets(const QString &repoDir);

    static QString riskLabel(GitStageRisk risk);

    /**
     * Unified-diff snippets keyed by repo-relative path, for AI staging review.
     * Tracked paths come from `git diff` + `git diff --cached`; untracked text
     * files get a short content preview. Snippets are truncated per-file and in total.
     */
    static QHash<QString, QString> collectPendingDiffs(const QString &repoDir,
                                                       const QVector<GitStageEntry> &entries,
                                                       int perFileMaxChars = 4000,
                                                       int totalMaxChars = 80000);

    /** `git diff HEAD --stat` overview for the classify prompt. */
    static QString collectDiffStat(const QString &repoDir);
};

#endif // GITSTAGEGUARD_H
