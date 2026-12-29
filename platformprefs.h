#ifndef PLATFORMPREFS_H
#define PLATFORMPREFS_H

#include <QByteArray>
#include <QString>

class QProcess;
class QStringList;

namespace PlatformPrefs {

enum class PlatformMode {
    Linux = 0,
    Windows = 1
};

PlatformMode mode();
void setMode(PlatformMode mode);
bool preferWindows();

QString gitBinary();
QString decodeProcessOutput(const QByteArray &raw);

// 关机/重启/注销已开始：此后不再启动新的 git 子进程。Windows 在会话结束
// 阶段拉起新进程会初始化失败(0xc0000142)，并弹出模态错误框阻塞关机。
void setSessionShuttingDown(bool shuttingDown);
bool isSessionShuttingDown();
// 会话即将结束时直接返回 false（不启动进程），调用方按启动失败处理即可。
bool startGitProcess(QProcess &process, const QStringList &args);

QString modeToString(PlatformMode mode);
PlatformMode modeFromString(const QString &value);
PlatformMode defaultMode();

} // namespace PlatformPrefs

#endif // PLATFORMPREFS_H
