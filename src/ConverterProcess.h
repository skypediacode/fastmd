#pragma once

#include "AppShutdown.h"

#include <QCoreApplication>
#include <QProcess>
#include <QThread>

#include <atomic>
#include <vector>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

// Shared by the export pipelines that run an external program on an export
// worker thread (Weavon, Typst) or own a long-running child (WinGet).
namespace ConverterProcess {

// Only the copy bundled next to the executable. A converter found on PATH
// would be an unpinned, unverified program of unknown version.
inline QString bundledWeavonPath()
{
    return QCoreApplication::applicationDirPath() + QStringLiteral("/tools/weavon/weavon.exe");
}

#ifdef Q_OS_WIN
// The child is assigned to a job object at creation, so a timeout or a
// cancellation stops the whole tree (Weavon launches curl, WinGet launches
// installers) before temporary directories are removed.
class Job
{
public:
    ~Job()
    {
        if (m_startup.lpAttributeList)
            DeleteProcThreadAttributeList(m_startup.lpAttributeList);
        if (m_job)
            CloseHandle(m_job);
    }

    // `newConsole` gives the child its own visible console instead of the
    // redirected pipes (used for WinGet, which may ask the user questions).
    bool configure(QProcess& process, bool newConsole = false)
    {
        m_job = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!m_job || !SetInformationJobObject(m_job, JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
            return false;

        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        if (!size)
            return false;
        m_attributes.resize(size);
        auto* attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(m_attributes.data());
        if (!InitializeProcThreadAttributeList(attributes, 1, 0, &size))
            return false;
        m_startup.lpAttributeList = attributes;
        if (!UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST,
                                       &m_job, sizeof(m_job), nullptr, nullptr))
            return false;

        process.setCreateProcessArgumentsModifier([this, newConsole](QProcess::CreateProcessArguments* args) {
            m_startup.StartupInfo = *args->startupInfo;
            m_startup.StartupInfo.cb = sizeof(m_startup);
            if (newConsole) {
                m_startup.StartupInfo.dwFlags &= ~STARTF_USESTDHANDLES;
                args->flags |= CREATE_NEW_CONSOLE;
            }
            args->startupInfo = &m_startup.StartupInfo;
            args->flags |= EXTENDED_STARTUPINFO_PRESENT;
        });
        return true;
    }

    void stop() const
    {
        if (!m_job)
            return;
        TerminateJobObject(m_job, 1);
        // Termination can still be in progress after the API returns. Wait for
        // children to release their current directory before removing it.
        for (int attempt = 0; attempt < 100; ++attempt) {
            JOBOBJECT_BASIC_ACCOUNTING_INFORMATION accounting{};
            if (!QueryInformationJobObject(m_job, JobObjectBasicAccountingInformation,
                                           &accounting, sizeof(accounting), nullptr)
                || accounting.ActiveProcesses == 0)
                return;
            QThread::msleep(20);
        }
    }

private:
    HANDLE m_job = nullptr;
    STARTUPINFOEXW m_startup{};
    std::vector<unsigned char> m_attributes;
};
#endif

// waitForFinished() timing out leaves the child still running, and ~QProcess
// then kills it and waits with *no* timeout -- so a wedged child turns an
// already-bad bounded stall into an unbounded one. Always leave the scope with
// the child actually reaped. Application shutdown or `cancel` ends it early.
inline bool waitForProcessBounded(QProcess& process, int startMs, int finishMs,
                                  const std::atomic_bool* cancel = nullptr, bool* timedOut = nullptr)
{
    if (timedOut)
        *timedOut = false;
    if (!process.waitForStarted(startMs)) {
        if (timedOut)
            *timedOut = process.error() == QProcess::Timedout;
        process.kill();
        process.waitForFinished(2000);
        return false;
    }
    constexpr int pollMs = 200;
    int remaining = finishMs;
    while (remaining > 0) {
        if (process.waitForFinished(qMin(pollMs, remaining)))
            return true;
        if (AppShutdown::started() || (cancel && cancel->load()))
            break;
        remaining -= pollMs;
    }
    if (timedOut)
        *timedOut = remaining <= 0;
    process.kill();
    process.waitForFinished(2000);
    return false;
}

} // namespace ConverterProcess
