#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QSet>
#include <QtGlobal>

#include <qt_windows.h>
#include <tlhelp32.h>

// Tells a large PDF render that is still working from one that is stuck.
//
// Chromium reports nothing between starting a print and finishing it, and a
// 14 MB document legitimately needs minutes, so a fixed wall-clock deadline
// kills healthy work. A wait therefore ends when the browser's process tree
// has used no CPU for the idle limit, or when a budget proportional to the
// document runs out (a script spinning forever is busy, not idle). Documents
// under 1 MiB of body HTML have budget == idle limit: a plain deadline, with
// no process sampling.
class PdfRenderWatchdog
{
public:
    // Chromium takes about 4-7 s per MiB of body HTML on a desktop CPU; the
    // allowance leaves roughly 10x for slow or loaded machines.
    static constexpr qint64 kBudgetMsPerMiB = 60000;

    static qint64 budgetMs(int idleMs, qint64 contentSize)
    {
        return idleMs + (contentSize >> 20) * kBudgetMsPerMiB;
    }

    PdfRenderWatchdog(quint32 rootPid, int idleMs, qint64 budget)
        : m_rootPid(rootPid), m_idleMs(idleMs), m_budgetMs(budget)
    {
        m_elapsed.start();
    }

    int pollIntervalMs() const { return qBound(1, m_idleMs, 100); }

    bool expired()
    {
        const qint64 now = m_elapsed.elapsed();
        if (now >= m_budgetMs)
            return true;
        if (m_budgetMs <= m_idleMs)
            return false;
        if (now - m_lastSample >= kSampleMs) {
            if (sampleBusy(now - m_lastSample))
                m_lastBusy = now;
            m_lastSample = now;
        }
        return now - m_lastBusy >= m_idleMs;
    }

private:
    static constexpr qint64 kSampleMs = 1000;

    // An idle browser still wakes for housekeeping, so count a sample as work
    // only above 5% of one core.
    bool sampleBusy(qint64 intervalMs)
    {
        const QHash<quint32, quint64> current = treeCpuTimes();
        quint64 used = 0;
        for (auto it = current.cbegin(); it != current.cend(); ++it) {
            const quint64 before = m_cpuTimes.value(it.key(), 0);
            if (it.value() > before)
                used += it.value() - before;
        }
        const bool haveBaseline = !m_cpuTimes.isEmpty();
        m_cpuTimes = current;
        return haveBaseline && used / 10000 >= quint64(intervalMs) / 20;
    }

    // CPU time (100 ns units) per live process in the tree under m_rootPid.
    QHash<quint32, quint64> treeCpuTimes() const
    {
        QHash<quint32, quint64> times;
        if (!m_rootPid)
            return times;
        const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snapshot == INVALID_HANDLE_VALUE)
            return times;
        QMultiHash<quint32, quint32> children;
        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        for (BOOL more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry))
            children.insert(entry.th32ParentProcessID, entry.th32ProcessID);
        CloseHandle(snapshot);

        QSet<quint32> seen;
        QList<quint32> pending { m_rootPid };
        while (!pending.isEmpty()) {
            const quint32 pid = pending.takeLast();
            if (!pid || seen.contains(pid))
                continue;
            seen.insert(pid);
            pending += children.values(pid);
            const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (!process)
                continue;
            FILETIME created, exited, kernel, user;
            if (GetProcessTimes(process, &created, &exited, &kernel, &user))
                times.insert(pid, ticks(kernel) + ticks(user));
            CloseHandle(process);
        }
        return times;
    }

    static quint64 ticks(const FILETIME& time)
    {
        return (quint64(time.dwHighDateTime) << 32) | time.dwLowDateTime;
    }

    const quint32 m_rootPid;
    const int m_idleMs;
    const qint64 m_budgetMs;
    QElapsedTimer m_elapsed;
    qint64 m_lastSample = 0;
    qint64 m_lastBusy = 0;
    QHash<quint32, quint64> m_cpuTimes;
};
