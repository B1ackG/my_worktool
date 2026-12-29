#include "platformprefs.h"

#include <QAtomicInt>
#include <QProcess>
#include <QSettings>
#include <QStringList>

namespace PlatformPrefs {
namespace {

const QString kOrg = QStringLiteral("LiChenYang");
const QString kApp = QStringLiteral("LinuxHelper");
const QString kKey = QStringLiteral("settings/platformMode");

QAtomicInt g_sessionShuttingDown(0);

} // namespace

PlatformMode defaultMode()
{
#ifdef Q_OS_WIN
    return PlatformMode::Windows;
#else
    return PlatformMode::Linux;
#endif
}

QString modeToString(PlatformMode m)
{
    return m == PlatformMode::Windows ? QStringLiteral("windows") : QStringLiteral("linux");
}

PlatformMode modeFromString(const QString &value)
{
    const QString v = value.trimmed().toLower();
    if (v == QStringLiteral("windows") || v == QStringLiteral("win")) {
        return PlatformMode::Windows;
    }
    if (v == QStringLiteral("linux") || v == QStringLiteral("unix")) {
        return PlatformMode::Linux;
    }
    return defaultMode();
}

PlatformMode mode()
{
    QSettings settings(kOrg, kApp);
    if (!settings.contains(kKey)) {
        return defaultMode();
    }
    return modeFromString(settings.value(kKey).toString());
}

void setMode(PlatformMode m)
{
    QSettings settings(kOrg, kApp);
    settings.setValue(kKey, modeToString(m));
}

bool preferWindows()
{
    return mode() == PlatformMode::Windows;
}

QString gitBinary()
{
    return preferWindows() ? QStringLiteral("git.exe") : QStringLiteral("git");
}

QString decodeProcessOutput(const QByteArray &raw)
{
    if (preferWindows()) {
        return QString::fromUtf8(raw);
    }
    return QString::fromLocal8Bit(raw);
}

void setSessionShuttingDown(bool shuttingDown)
{
    g_sessionShuttingDown.storeRelease(shuttingDown ? 1 : 0);
}

bool isSessionShuttingDown()
{
    return g_sessionShuttingDown.loadAcquire() != 0;
}

bool startGitProcess(QProcess &process, const QStringList &args)
{
    if (isSessionShuttingDown())
        return false;
    process.start(gitBinary(), args);
    return true;
}

} // namespace PlatformPrefs
