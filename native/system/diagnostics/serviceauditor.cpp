#include "serviceauditor.h"

#include <QProcess>
#include <QStandardPaths>
#include <QTimer>

namespace MeoDiagnostics {

namespace {

constexpr int kMaxMemoryHistorySamples = 30;
constexpr qint64 kMinMemoryGrowthBytes = 32LL * 1024LL * 1024LL; // 32 MiB
constexpr qint64 kMaxBatchUnits = 80;

QString keyString(const QString &scope, const QString &unit)
{
    return scope + QLatin1Char(':') + unit;
}

QString formatBytesSimple(qint64 bytes)
{
    if (bytes < 0)
        return QStringLiteral("N/A");
    const double mib = static_cast<double>(bytes) / (1024.0 * 1024.0);
    if (mib >= 1024.0)
        return QStringLiteral("%1 GiB").arg(QString::number(mib / 1024.0, 'f', 1));
    return QStringLiteral("%1 MiB").arg(QString::number(mib, 'f', 1));
}

} // namespace

ServiceAuditor::ServiceAuditor(QObject *parent)
    : QObject(parent)
{
}

ServiceAuditor::~ServiceAuditor()
{
    cancelPending();
}

void ServiceAuditor::cancelPending()
{
    ++m_generation;
    m_pendingQueries = 0;
    const auto procs = m_activeProcesses;
    m_activeProcesses.clear();
    for (QProcess *proc : procs) {
        if (!proc)
            continue;
        proc->disconnect(this);
        if (proc->state() != QProcess::NotRunning) {
            proc->kill();
            proc->waitForFinished(200);
        }
        proc->deleteLater();
    }
}

void ServiceAuditor::updateFromServices(const QVariantList &services, bool servicesAvailable, bool fetchDetails)
{
    m_queried = true;
    m_available = servicesAvailable;
    m_baseEntries.clear();

    QStringList userUnitsToQuery;
    QStringList systemUnitsToQuery;

    for (const QVariant &v : services) {
        const QVariantMap m = v.toMap();
        ServiceAuditEntry entry;
        entry.unit = m.value(QStringLiteral("unit")).toString();
        entry.scope = m.value(QStringLiteral("scope")).toString().toLower();
        entry.activeState = m.value(QStringLiteral("activeState")).toString();
        entry.subState = m.value(QStringLiteral("subState")).toString();
        entry.description = m.value(QStringLiteral("description")).toString();
        entry.actionable = m.value(QStringLiteral("actionable")).toBool();

        if (entry.unit.isEmpty())
            continue;

        m_baseEntries.append(entry);

        const bool interesting = (entry.activeState == QLatin1String("active")
                                  || entry.activeState == QLatin1String("failed")
                                  || entry.activeState == QLatin1String("activating")
                                  || entry.activeState == QLatin1String("deactivating"));
        if (fetchDetails && interesting) {
            if (entry.scope == QLatin1String("user") && userUnitsToQuery.size() < kMaxBatchUnits) {
                userUnitsToQuery.append(entry.unit);
            } else if (entry.scope == QLatin1String("system") && systemUnitsToQuery.size() < kMaxBatchUnits) {
                systemUnitsToQuery.append(entry.unit);
            }
        }
    }

    rebuildResults();
    Q_EMIT auditUpdated();

    if (!fetchDetails || !servicesAvailable)
        return;

    cancelPending();
    if (!userUnitsToQuery.isEmpty())
        queryScopeProperties(QStringLiteral("user"), userUnitsToQuery);
    if (!systemUnitsToQuery.isEmpty())
        queryScopeProperties(QStringLiteral("system"), systemUnitsToQuery);
}

void ServiceAuditor::queryScopeProperties(const QString &scope, const QStringList &units)
{
    const QString systemctl = QStandardPaths::findExecutable(QStringLiteral("systemctl"));
    if (systemctl.isEmpty() || units.isEmpty())
        return;

    auto *proc = new QProcess(this);
    m_activeProcesses.append(proc);
    ++m_pendingQueries;
    const quint64 gen = m_generation;

    QStringList args;
    if (scope == QLatin1String("user"))
        args << QStringLiteral("--user");
    args << QStringLiteral("show");
    args << units;
    args << QStringLiteral("--no-pager");
    args << QStringLiteral("--property=Id,Result,ExecMainCode,ExecMainStatus,NRestarts,MemoryCurrent,TasksCurrent,CPUUsageNSec,TimeoutStopUSec");

    proc->setProgram(systemctl);
    proc->setArguments(args);
    proc->setStandardErrorFile(QProcess::nullDevice());

    connect(proc, &QProcess::finished, this, [this, proc, scope, gen](int exitCode, QProcess::ExitStatus status) {
        m_activeProcesses.removeOne(proc);
        proc->deleteLater();
        if (gen != m_generation)
            return;

        if (m_pendingQueries > 0)
            --m_pendingQueries;

        if (status == QProcess::NormalExit && exitCode == 0) {
            QHash<QString, QVariantMap> parsed;
            const QList<QByteArray> lines = proc->readAllStandardOutput().split('\n');
            QVariantMap current;
            auto flushCurrent = [&]() {
                const QString id = current.value(QStringLiteral("id")).toString();
                if (!id.isEmpty())
                    parsed.insert(id, current);
                current.clear();
            };

            for (const QByteArray &rawLine : lines) {
                const QByteArray line = rawLine.trimmed();
                if (line.isEmpty()) {
                    flushCurrent();
                    continue;
                }
                const int eq = line.indexOf('=');
                if (eq <= 0)
                    continue;
                const QByteArray k = line.left(eq);
                const QString v = QString::fromUtf8(line.mid(eq + 1)).trimmed();

                auto toI64 = [&](const QString &field) {
                    bool ok = false;
                    const qint64 n = v.toLongLong(&ok);
                    // systemd reports [not set] or UINT64_MAX for unset MemoryCurrent/TasksCurrent
                    if (!ok || n < 0 || v == QLatin1String("18446744073709551615"))
                        current.insert(field, static_cast<qint64>(-1));
                    else
                        current.insert(field, n);
                };

                if (k == "Id") current.insert(QStringLiteral("id"), v);
                else if (k == "Result") current.insert(QStringLiteral("result"), v);
                else if (k == "ExecMainCode") toI64(QStringLiteral("execMainCode"));
                else if (k == "ExecMainStatus") toI64(QStringLiteral("execMainStatus"));
                else if (k == "NRestarts") toI64(QStringLiteral("restartCount"));
                else if (k == "MemoryCurrent") toI64(QStringLiteral("memoryCurrentBytes"));
                else if (k == "TasksCurrent") toI64(QStringLiteral("tasksCurrent"));
                else if (k == "TimeoutStopUSec") toI64(QStringLiteral("timeoutStopUsec"));
                else if (k == "CPUUsageNSec") {
                    bool ok = false;
                    const double ns = v.toDouble(&ok);
                    current.insert(QStringLiteral("cpuUsageSeconds"),
                                   (ok && v != QLatin1String("18446744073709551615")) ? ns / 1e9 : -1.0);
                }
            }
            flushCurrent();
            applyPropertyMap(scope, parsed);
        }

        rebuildResults();
        Q_EMIT auditUpdated();
    });

    proc->start();
    QTimer::singleShot(5000, proc, [proc]() {
        if (proc->state() != QProcess::NotRunning)
            proc->kill();
    });
}

void ServiceAuditor::applyPropertyMap(const QString &scope, const QHash<QString, QVariantMap> &propsByUnit)
{
    for (auto it = propsByUnit.cbegin(); it != propsByUnit.cend(); ++it) {
        const ServiceKey key{scope, it.key()};
        m_cachedProps.insert(key, it.value());

        const qint64 mem = it.value().value(QStringLiteral("memoryCurrentBytes"), -1).toLongLong();
        if (mem > 0) {
            auto &hist = m_memoryHistory[key];
            hist.append(mem);
            if (hist.size() > kMaxMemoryHistorySamples)
                hist.removeFirst();
        }
    }
}

void ServiceAuditor::rebuildResults()
{
    m_entries.clear();
    m_entryByKey.clear();
    m_issues.clear();

    for (ServiceAuditEntry entry : std::as_const(m_baseEntries)) {
        const ServiceKey key{entry.scope, entry.unit};
        const QVariantMap props = m_cachedProps.value(key);
        if (!props.isEmpty()) {
            entry.result = props.value(QStringLiteral("result")).toString();
            entry.execMainCode = props.value(QStringLiteral("execMainCode")).toInt();
            entry.execMainStatus = props.value(QStringLiteral("execMainStatus")).toInt();
            entry.restartCount = props.value(QStringLiteral("restartCount"), -1).toLongLong();
            entry.memoryCurrentBytes = props.value(QStringLiteral("memoryCurrentBytes"), -1).toLongLong();
            entry.tasksCurrent = props.value(QStringLiteral("tasksCurrent"), -1).toLongLong();
            entry.cpuUsageSeconds = props.value(QStringLiteral("cpuUsageSeconds"), -1.0).toDouble();
            entry.timeoutStopUsec = props.value(QStringLiteral("timeoutStopUsec"), -1).toLongLong();
        }

        const ServiceAuditEntry audited = evaluateEntry(entry, m_memoryHistory.value(key));
        m_entries.append(audited);
        m_entryByKey.insert(key, audited);
        m_issues.append(audited.issues);
    }
}

ServiceAuditEntry ServiceAuditor::entryFor(const QString &unit, const QString &scope) const
{
    return m_entryByKey.value(ServiceKey{scope.toLower(), unit});
}

ServicesOverviewInput ServiceAuditor::overview() const
{
    ServicesOverviewInput out;
    out.queried = m_queried;
    out.available = m_available;
    out.totalCount = m_entries.size();
    for (const ServiceAuditEntry &e : m_entries) {
        switch (e.healthState) {
        case ServiceHealthState::Failed:
            ++out.failedCount;
            break;
        case ServiceHealthState::Warning:
            ++out.warningCount;
            break;
        case ServiceHealthState::Healthy:
        case ServiceHealthState::Inactive:
            ++out.healthyCount;
            break;
        }
    }
    return out;
}

ServiceAuditEntry ServiceAuditor::evaluateEntry(const ServiceAuditEntry &input,
                                                const QVector<qint64> &memoryHistoryBytes)
{
    ServiceAuditEntry out = input;
    out.issues.clear();
    const QString scopeLabel = (out.scope == QLatin1String("system"))
        ? QStringLiteral("System Service")
        : QStringLiteral("User Service");
    const QDateTime now = QDateTime::currentDateTime();

    const bool isFailed = (out.activeState == QLatin1String("failed")
                           || out.subState == QLatin1String("failed"));
    const bool isTimeout = (out.result == QLatin1String("timeout"));
    const bool isRestarting = (out.restartCount >= 3);

    if (isFailed) {
        out.healthState = ServiceHealthState::Failed;
        out.healthLabel = QStringLiteral("Failed");
        QString reason = out.result.isEmpty() ? QStringLiteral("failed") : out.result;
        if (out.execMainStatus > 0)
            reason += QStringLiteral(" (exit %1)").arg(out.execMainStatus);
        out.summary = QStringLiteral("%1 failed: %2").arg(scopeLabel, reason);

        out.issues.append(DiagnosticIssue{
            QStringLiteral("service.failed.%1").arg(keyString(out.scope, out.unit)),
            QStringLiteral("Service failed: %1").arg(out.unit),
            QStringLiteral("service"),
            DiagnosticSeverity::Critical,
            EvidenceLevel::Confirmed,
            QStringLiteral("%1 (%2) entered failed state (result: %3, exit status: %4).")
                .arg(out.unit, scopeLabel,
                     out.result.isEmpty() ? QStringLiteral("unknown") : out.result)
                .arg(out.execMainStatus),
            QStringLiteral("Background functionality provided by this unit is currently unavailable."),
            out.actionable
                ? QStringLiteral("Open Services to inspect unit details or restart %1.").arg(out.unit)
                : QStringLiteral("Open Services to inspect unit details (system services require administrator privileges to restart)."),
            QVariantMap{{QStringLiteral("unit"), out.unit},
                        {QStringLiteral("scope"), out.scope},
                        {QStringLiteral("result"), out.result},
                        {QStringLiteral("execMainStatus"), out.execMainStatus}},
            QStringLiteral("services"),
            out.unit,
            out.scope,
            now,
        });
        return out;
    }

    if (isTimeout) {
        out.healthState = ServiceHealthState::Warning;
        out.healthLabel = QStringLiteral("Timeout");
        out.summary = QStringLiteral("%1 experienced a timeout").arg(scopeLabel);

        out.issues.append(DiagnosticIssue{
            QStringLiteral("service.timeout.%1").arg(keyString(out.scope, out.unit)),
            QStringLiteral("Service timeout: %1").arg(out.unit),
            QStringLiteral("service"),
            DiagnosticSeverity::Warning,
            EvidenceLevel::Confirmed,
            QStringLiteral("%1 (%2) reported Result=timeout.").arg(out.unit, scopeLabel),
            QStringLiteral("Service stop or start timeouts can delay session logout or system shutdown."),
            QStringLiteral("Review %1 in Services and check if lingering child processes are blocking shutdown.").arg(out.unit),
            QVariantMap{{QStringLiteral("unit"), out.unit},
                        {QStringLiteral("scope"), out.scope},
                        {QStringLiteral("timeoutStopUsec"), out.timeoutStopUsec}},
            QStringLiteral("services"),
            out.unit,
            out.scope,
            now,
        });
    }

    if (isRestarting) {
        out.healthState = ServiceHealthState::Warning;
        out.healthLabel = QStringLiteral("Restarting");
        out.summary = QStringLiteral("%1 restarted %2 times").arg(scopeLabel).arg(out.restartCount);

        out.issues.append(DiagnosticIssue{
            QStringLiteral("service.restarts.%1").arg(keyString(out.scope, out.unit)),
            QStringLiteral("Frequent service restarts: %1").arg(out.unit),
            QStringLiteral("service"),
            DiagnosticSeverity::Warning,
            EvidenceLevel::Confirmed,
            QStringLiteral("%1 (%2) has restarted %3 times (NRestarts=%3).")
                .arg(out.unit, scopeLabel)
                .arg(out.restartCount),
            QStringLiteral("Repeated restarts indicate the service is crashing or exiting unexpectedly."),
            QStringLiteral("Inspect %1 in Services and review its state or configuration.").arg(out.unit),
            QVariantMap{{QStringLiteral("unit"), out.unit},
                        {QStringLiteral("scope"), out.scope},
                        {QStringLiteral("restartCount"), out.restartCount}},
            QStringLiteral("services"),
            out.unit,
            out.scope,
            now,
        });
    }

    // Check sustained memory growth across >= 6 samples (Suspected only, never Confirmed leak)
    if (memoryHistoryBytes.size() >= 6) {
        const qint64 first = memoryHistoryBytes.first();
        const qint64 last = memoryHistoryBytes.last();
        int nonDecreasingSteps = 0;
        for (int i = 1; i < memoryHistoryBytes.size(); ++i) {
            if (memoryHistoryBytes.at(i) >= memoryHistoryBytes.at(i - 1))
                ++nonDecreasingSteps;
        }
        const bool steadyClimb = nonDecreasingSteps >= (memoryHistoryBytes.size() - 2);
        const qint64 delta = last - first;
        if (steadyClimb && first > 0 && delta >= kMinMemoryGrowthBytes && (delta * 4 >= first)) {
            if (out.healthState == ServiceHealthState::Healthy) {
                out.healthState = ServiceHealthState::Warning;
                out.healthLabel = QStringLiteral("Memory Growth");
                out.summary = QStringLiteral("Memory grew from %1 to %2")
                    .arg(formatBytesSimple(first), formatBytesSimple(last));
            }
            out.issues.append(DiagnosticIssue{
                QStringLiteral("service.memgrowth.%1").arg(keyString(out.scope, out.unit)),
                QStringLiteral("Suspected memory growth: %1").arg(out.unit),
                QStringLiteral("service"),
                DiagnosticSeverity::Warning,
                EvidenceLevel::Suspected,
                QStringLiteral("%1 memory increased from %2 to %3 across %4 samples.")
                    .arg(out.unit, formatBytesSimple(first), formatBytesSimple(last))
                    .arg(memoryHistoryBytes.size()),
                QStringLiteral("Sustained growth may indicate a memory leak or unbounded cache, though workload spikes can look similar."),
                QStringLiteral("Monitor %1 over a longer period in Services or Processes before restarting.").arg(out.unit),
                QVariantMap{{QStringLiteral("unit"), out.unit},
                            {QStringLiteral("scope"), out.scope},
                            {QStringLiteral("firstBytes"), first},
                            {QStringLiteral("lastBytes"), last}},
                QStringLiteral("services"),
                out.unit,
                out.scope,
                now,
            });
        }
    }

    if (out.issues.isEmpty()) {
        if (out.activeState == QLatin1String("active")) {
            out.healthState = ServiceHealthState::Healthy;
            out.healthLabel = QStringLiteral("Healthy");
            out.summary = QStringLiteral("%1 is active").arg(scopeLabel);
        } else {
            out.healthState = ServiceHealthState::Inactive;
            out.healthLabel = QStringLiteral("Inactive");
            out.summary = QStringLiteral("%1 is %2").arg(scopeLabel, out.activeState);
        }
    }

    return out;
}

} // namespace MeoDiagnostics
