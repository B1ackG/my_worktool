#include "mainwindow.h"
#include "appstyle.h"
#include "numericexpr.h"
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QStyleFactory>

#ifdef Q_OS_WIN
#include <windows.h>
#include <string>
#endif

// GNOME autostart often races Xft.dpi: Qt then uses physical DPI (~188 on HiDPI)
// as logical DPI and point fonts become ~2x. Prefer X resources; else 96.
static int resolveSessionFontDpi()
{
#ifdef Q_OS_WIN
    return 96;
#else
    QProcess xrdb;
    xrdb.start(QStringLiteral("xrdb"), {QStringLiteral("-query")});
    if (!xrdb.waitForFinished(800) || xrdb.exitStatus() != QProcess::NormalExit || xrdb.exitCode() != 0)
        return 96;
    const QList<QByteArray> lines = xrdb.readAllStandardOutput().split('\n');
    for (const QByteArray &line : lines) {
        if (!line.startsWith("Xft.dpi:"))
            continue;
        bool ok = false;
        const int dpi = line.mid(8).trimmed().toInt(&ok);
        if (ok && dpi >= 48 && dpi <= 480)
            return dpi;
    }
    return 96;
#endif
}

#ifdef Q_OS_WIN
// HKCU Run / Startup shortcuts often start with CWD=System32. Pin CWD, PATH and
// the platform plugin dir to the exe folder before QApplication loads QPA.
static void prepareWindowsAppEnvironment()
{
    wchar_t modulePath[MAX_PATH];
    const DWORD n = GetModuleFileNameW(nullptr, modulePath, MAX_PATH);
    if (n == 0 || n >= MAX_PATH)
        return;

    wchar_t *lastSlash = wcsrchr(modulePath, L'\\');
    if (!lastSlash)
        return;
    *lastSlash = L'\0';

    const std::wstring dir(modulePath);
    SetCurrentDirectoryW(dir.c_str());
    SetDllDirectoryW(dir.c_str());

    const std::wstring platforms = dir + L"\\platforms";
    const DWORD attrs = GetFileAttributesW(platforms.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY))
        SetEnvironmentVariableW(L"QT_QPA_PLATFORM_PLUGIN_PATH", platforms.c_str());

    wchar_t oldPath[32768];
    const DWORD oldLen = GetEnvironmentVariableW(L"PATH", oldPath, 32768);
    if (oldLen > 0 && oldLen < 32767) {
        const std::wstring combined = dir + L';' + oldPath;
        SetEnvironmentVariableW(L"PATH", combined.c_str());
    } else {
        SetEnvironmentVariableW(L"PATH", dir.c_str());
    }
}
#endif

namespace {

QString normalizedExePath(const QString &path)
{
    return QDir::toNativeSeparators(QDir::cleanPath(QDir::fromNativeSeparators(path)));
}

bool sameExecutable(const QString &a, const QString &b)
{
#ifdef Q_OS_WIN
    return normalizedExePath(a).compare(normalizedExePath(b), Qt::CaseInsensitive) == 0;
#else
    return normalizedExePath(a) == normalizedExePath(b);
#endif
}

// If the startup entry still launches an older build, hand over to the build
// that was last run manually (recorded in QSettings) and let the old process
// exit. The newer process then refreshes the startup entry to itself.
bool handOffToLatestExecutable()
{
    const QString currentExe = QCoreApplication::applicationFilePath();
    QSettings settings(QStringLiteral("LiChenYang"), QStringLiteral("LinuxHelper"));
    const QString latestExe = settings.value(QStringLiteral("autostart/lastExePath")).toString();
    if (latestExe.isEmpty() || sameExecutable(latestExe, currentExe))
        return false;
    if (!QFileInfo::exists(latestExe))
        return false;
    if (!QCoreApplication::arguments().contains(QStringLiteral("--autostart")))
        return false;
    return QProcess::startDetached(latestExe, QStringList() << QStringLiteral("--autostart"));
}

} // namespace

int main(int argc, char *argv[])
{
#ifdef Q_OS_WIN
    // 必须在创建任何子进程之前设置（子进程会继承该错误模式）：
    // 关机/重启时系统正在结束会话，此时拉起的 git.exe 等子进程可能初始化失败
    // (0xc0000142)，默认会弹出“应用程序无法正常启动”模态框阻塞关机。
    // SEM_FAILCRITICALERRORS 让这类失败只返回错误码，不再弹框。
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    prepareWindowsAppEnvironment();
#endif

    if (qEnvironmentVariableIsEmpty("QT_FONT_DPI"))
        qputenv("QT_FONT_DPI", QByteArray::number(resolveSessionFontDpi()));

    QApplication a(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("LiChenYang"));
    QApplication::setApplicationName(QStringLiteral("LinuxHelper"));
    QApplication::setApplicationDisplayName(QStringLiteral("李晨阳的linux工作助手"));

    // Fusion gives consistent controls across distros; the look comes from AppStyle.
    if (QStyleFactory::keys().contains(QStringLiteral("Fusion")))
        QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    // 统一视觉主题（字体、调色板、全局样式表）
    AppStyle::install(a);
    NumericExpr::Filter::install(&a);

    // Keep process alive when main window is hidden to the system tray.
    QApplication::setQuitOnLastWindowClosed(false);

    if (handOffToLatestExecutable())
        return 0;

    // Remember the build that actually runs so a stale startup entry can hand
    // off to it on the next boot.
    {
        QSettings settings(QStringLiteral("LiChenYang"), QStringLiteral("LinuxHelper"));
        settings.setValue(QStringLiteral("autostart/lastExePath"),
                          normalizedExePath(QCoreApplication::applicationFilePath()));
    }

    MainWindow w;
    w.show();

    return a.exec();
}
