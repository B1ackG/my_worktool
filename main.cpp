#include "mainwindow.h"
#include "appstyle.h"
#include "numericexpr.h"
#include <QApplication>
#include <QProcess>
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

int main(int argc, char *argv[])
{
#ifdef Q_OS_WIN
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

    MainWindow w;
    w.show();

    return a.exec();
}
