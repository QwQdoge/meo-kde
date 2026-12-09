#include "diagnosticengine.h"

#include <QLocale>
#include <algorithm>

namespace MeoDiagnostics {

namespace {

QString formatBytes(qint64 bytes)
{
    if (bytes <= 0)
        return QStringLiteral("0 B");
    const QLocale locale;
    return locale.formattedDataSize(bytes, 1, QLocale::DataSizeIecFormat);
}

HealthStatus maxStatus(HealthStatus a, HealthStatus b)
{
    auto rank = [](HealthStatus s) {
        switch (s) {
        case HealthStatus::Critical:    return 4;
        case HealthStatus::Warning:     return 3;
        case HealthStatus::Scanning:    return 2;
        case HealthStatus::Unavailable: return 1;
        case HealthStatus::Healthy:     return 0;
        }
        return 0;
    };
    return rank(a) >= rank(b) ? a : b;
}

QString statusLabel(HealthStatus s)
{
    switch (s) {
    case HealthStatus::Healthy:     return QStringLiteral("Normal");
    case HealthStatus::Warning:     return QStringLiteral("Warning");
    case HealthStatus::Critical:    return QStringLiteral("Critical");
    case HealthStatus::Unavailable: return QStringLiteral("Unavailable");
    case HealthStatus::Scanning:    return QStringLiteral("Scanning");
    }
    return QStringLiteral("Unavailable");
}

} // namespace

SystemHealthSnapshot DiagnosticEngine::evaluate(const PerformanceInput &perf,
                                                const ServicesOverviewInput &services,
                                                const QList<DiagnosticIssue> &serviceIssues,
                                                const QList<DiagnosticIssue> &extraIssues,
                                                const QDateTime &now)
{
    SystemHealthSnapshot snapshot;
    snapshot.lastScan = now;

    // ── 1. CPU & Thermal ────────────────────────────────────────────────────
    HealthMetricSummary cpu;
    cpu.key = QStringLiteral("cpu");
    cpu.label = QStringLiteral("CPU");
    if (!perf.available || !perf.sampled) {
        cpu.available = false;
        cpu.status = perf.available ? HealthStatus::Scanning : HealthStatus::Unavailable;
        cpu.statusText = statusLabel(cpu.status);
        cpu.valueText = QStringLiteral("—");
        cpu.detailText = perf.available ? QStringLiteral("Sampling CPU metrics…")
                                        : QStringLiteral("CPU telemetry unavailable");
    } else {
        cpu.available = true;
        cpu.status = HealthStatus::Healthy;
        cpu.valueText = QStringLiteral("%1%").arg(qRound(perf.cpuUsage));

        QStringList details;
        details << QStringLiteral("Load %1").arg(QString::number(perf.loadAverage1, 'f', 2));
        if (perf.cpuTemperature > 0.0) {
            details << QStringLiteral("%1 °C").arg(qRound(perf.cpuTemperature));
        }
        cpu.detailText = details.join(QStringLiteral(" · "));

        if (perf.cpuTemperature >= 95.0) {
            cpu.status = HealthStatus::Critical;
            snapshot.issues.append(DiagnosticIssue{
                QStringLiteral("cpu.thermal.critical"),
                QStringLiteral("CPU temperature is critically high"),
                QStringLiteral("cpu"),
                DiagnosticSeverity::Critical,
                EvidenceLevel::Confirmed,
                QStringLiteral("CPU package temperature reached %1 °C.").arg(qRound(perf.cpuTemperature)),
                QStringLiteral("Sustained temperatures near 95 °C cause thermal throttling and can trigger emergency shutdowns."),
                QStringLiteral("Check cooling fans, close heavy workloads in Processes, or switch to a cooler power profile."),
                QVariantMap{{QStringLiteral("temperatureC"), perf.cpuTemperature}},
                QStringLiteral("processes"),
                {},
                {},
                now,
            });
        } else if (perf.cpuTemperature >= 85.0) {
            cpu.status = HealthStatus::Warning;
            snapshot.issues.append(DiagnosticIssue{
                QStringLiteral("cpu.thermal.warning"),
                QStringLiteral("CPU temperature is elevated"),
                QStringLiteral("cpu"),
                DiagnosticSeverity::Warning,
                EvidenceLevel::Confirmed,
                QStringLiteral("CPU temperature is %1 °C.").arg(qRound(perf.cpuTemperature)),
                QStringLiteral("High thermal load can reduce boost clocks and increase fan noise."),
                QStringLiteral("Inspect top CPU consumers in Processes or verify airflow."),
                QVariantMap{{QStringLiteral("temperatureC"), perf.cpuTemperature}},
                QStringLiteral("processes"),
                {},
                {},
                now,
            });
        }

        const double perCoreLoad = perf.logicalCores > 0
            ? perf.loadAverage1 / static_cast<double>(perf.logicalCores)
            : perf.loadAverage1;
        if (perf.cpuUsage >= 95.0 && perCoreLoad >= 1.5) {
            cpu.status = maxStatus(cpu.status, HealthStatus::Warning);
            snapshot.issues.append(DiagnosticIssue{
                QStringLiteral("cpu.saturation"),
                QStringLiteral("CPU is saturated"),
                QStringLiteral("cpu"),
                DiagnosticSeverity::Warning,
                EvidenceLevel::Confirmed,
                QStringLiteral("CPU usage is %1% with 1-minute load %2 across %3 logical cores.")
                    .arg(qRound(perf.cpuUsage))
                    .arg(QString::number(perf.loadAverage1, 'f', 2))
                    .arg(perf.logicalCores),
                QStringLiteral("Runnable threads are queuing for CPU time, which can make the desktop feel sluggish."),
                QStringLiteral("Review CPU-heavy processes in Processes and stop or deprioritize runaway tasks."),
                QVariantMap{{QStringLiteral("cpuUsage"), perf.cpuUsage},
                            {QStringLiteral("load1"), perf.loadAverage1}},
                QStringLiteral("processes"),
                {},
                {},
                now,
            });
        }
        cpu.statusText = statusLabel(cpu.status);
    }
    snapshot.cpuSummary = cpu;

    // ── 2. Memory (do NOT claim memory leak from total RAM % alone) ─────────
    HealthMetricSummary mem;
    mem.key = QStringLiteral("memory");
    mem.label = QStringLiteral("Memory");
    if (!perf.available || !perf.sampled || perf.memoryTotalBytes <= 0) {
        mem.available = false;
        mem.status = perf.available ? HealthStatus::Scanning : HealthStatus::Unavailable;
        mem.statusText = statusLabel(mem.status);
        mem.valueText = QStringLiteral("—");
        mem.detailText = perf.available ? QStringLiteral("Sampling memory metrics…")
                                        : QStringLiteral("Memory telemetry unavailable");
    } else {
        mem.available = true;
        mem.status = HealthStatus::Healthy;
        mem.valueText = formatBytes(perf.memoryUsedBytes);
        mem.detailText = QStringLiteral("%1% of %2")
            .arg(qRound(perf.memoryUsage))
            .arg(formatBytes(perf.memoryTotalBytes));

        const QVariantMap memPsi = perf.pressure.value(QStringLiteral("memory")).toMap();
        const bool psiAvail = perf.pressure.value(QStringLiteral("available")).toBool();
        const double memSome10 = memPsi.value(QStringLiteral("someAvg10")).toDouble();
        const double memFull10 = memPsi.value(QStringLiteral("fullAvg10")).toDouble();

        const double swapRatio = perf.swapTotalBytes > 0
            ? (static_cast<double>(perf.swapUsedBytes) / static_cast<double>(perf.swapTotalBytes)) * 100.0
            : 0.0;

        if ((psiAvail && memFull10 >= 5.0) || (perf.memoryUsage >= 95.0 && swapRatio >= 75.0)) {
            mem.status = HealthStatus::Critical;
            snapshot.issues.append(DiagnosticIssue{
                QStringLiteral("memory.pressure.critical"),
                QStringLiteral("Severe memory pressure detected"),
                QStringLiteral("memory"),
                DiagnosticSeverity::Critical,
                EvidenceLevel::Confirmed,
                QStringLiteral("RAM usage is %1% (%2 / %3) with memory stall pressure (full=%4%, some=%5%).")
                    .arg(qRound(perf.memoryUsage))
                    .arg(formatBytes(perf.memoryUsedBytes), formatBytes(perf.memoryTotalBytes))
                    .arg(QString::number(memFull10, 'f', 1), QString::number(memSome10, 'f', 1)),
                QStringLiteral("Tasks are stalling while waiting for memory reclamation, risking OOM kills or UI freezes."),
                QStringLiteral("Sort by Memory in Processes and close unused memory-intensive applications."),
                QVariantMap{{QStringLiteral("memoryUsage"), perf.memoryUsage},
                            {QStringLiteral("memFull10"), memFull10},
                            {QStringLiteral("swapRatio"), swapRatio}},
                QStringLiteral("processes"),
                {},
                {},
                now,
            });
        } else if (perf.memoryUsage >= 90.0 || (psiAvail && memSome10 >= 15.0)) {
            mem.status = HealthStatus::Warning;
            snapshot.issues.append(DiagnosticIssue{
                QStringLiteral("memory.utilization.high"),
                QStringLiteral("High memory utilization"),
                QStringLiteral("memory"),
                DiagnosticSeverity::Warning,
                EvidenceLevel::Confirmed,
                QStringLiteral("RAM usage is %1% (%2 available of %3).")
                    .arg(qRound(perf.memoryUsage))
                    .arg(formatBytes(perf.memoryAvailableBytes), formatBytes(perf.memoryTotalBytes)),
                QStringLiteral("Available headroom is low; launching additional heavy apps may trigger swapping or stalls."),
                QStringLiteral("Inspect top memory consumers in Processes or check Performance for swap activity."),
                QVariantMap{{QStringLiteral("memoryUsage"), perf.memoryUsage},
                            {QStringLiteral("memoryAvailableBytes"), perf.memoryAvailableBytes}},
                QStringLiteral("processes"),
                {},
                {},
                now,
            });
        }
        mem.statusText = statusLabel(mem.status);
    }
    snapshot.memorySummary = mem;

    // ── 3. PSI (Pressure Stall Information) ─────────────────────────────────
    HealthMetricSummary psi;
    psi.key = QStringLiteral("psi");
    psi.label = QStringLiteral("System Pressure (PSI)");
    const bool psiAvail = perf.pressure.value(QStringLiteral("available")).toBool();
    if (!perf.available || !perf.sampled) {
        psi.available = false;
        psi.status = perf.available ? HealthStatus::Scanning : HealthStatus::Unavailable;
        psi.statusText = statusLabel(psi.status);
        psi.valueText = QStringLiteral("—");
        psi.detailText = QStringLiteral("Waiting for sample…");
    } else if (!psiAvail) {
        psi.available = false;
        psi.status = HealthStatus::Unavailable;
        psi.statusText = statusLabel(psi.status);
        psi.valueText = QStringLiteral("Unavailable");
        psi.detailText = QStringLiteral("/proc/pressure/* not exposed by kernel");
    } else {
        psi.available = true;
        psi.status = HealthStatus::Healthy;
        const double cpuSome10 = perf.pressure.value(QStringLiteral("cpu")).toMap().value(QStringLiteral("someAvg10")).toDouble();
        const double memSome10 = perf.pressure.value(QStringLiteral("memory")).toMap().value(QStringLiteral("someAvg10")).toDouble();
        const double ioSome10 = perf.pressure.value(QStringLiteral("io")).toMap().value(QStringLiteral("someAvg10")).toDouble();
        const double peakSome = std::max({cpuSome10, memSome10, ioSome10});

        psi.valueText = QStringLiteral("%1%").arg(QString::number(peakSome, 'f', 1));
        psi.detailText = QStringLiteral("CPU %1% · Mem %2% · IO %3%")
            .arg(QString::number(cpuSome10, 'f', 1),
                 QString::number(memSome10, 'f', 1),
                 QString::number(ioSome10, 'f', 1));

        if (ioSome10 >= 50.0) {
            psi.status = HealthStatus::Critical;
            snapshot.issues.append(DiagnosticIssue{
                QStringLiteral("psi.io.critical"),
                QStringLiteral("Severe I/O stall pressure"),
                QStringLiteral("psi"),
                DiagnosticSeverity::Critical,
                EvidenceLevel::Confirmed,
                QStringLiteral("I/O pressure someAvg10 is %1%.").arg(QString::number(ioSome10, 'f', 1)),
                QStringLiteral("Processes are spending half or more of their time blocked on disk or storage I/O."),
                QStringLiteral("Check Disk activity in Performance and top Disk consumers in Processes."),
                QVariantMap{{QStringLiteral("ioSome10"), ioSome10}},
                QStringLiteral("performance"),
                {},
                {},
                now,
            });
        } else if (cpuSome10 >= 25.0 || ioSome10 >= 20.0) {
            psi.status = HealthStatus::Warning;
            snapshot.issues.append(DiagnosticIssue{
                QStringLiteral("psi.contention.warning"),
                QStringLiteral("Resource contention detected (PSI)"),
                QStringLiteral("psi"),
                DiagnosticSeverity::Warning,
                EvidenceLevel::Confirmed,
                QStringLiteral("10s stall pressure: CPU %1%, Memory %2%, IO %3%.")
                    .arg(QString::number(cpuSome10, 'f', 1),
                         QString::number(memSome10, 'f', 1),
                         QString::number(ioSome10, 'f', 1)),
                QStringLiteral("Some tasks are experiencing measurable scheduling or I/O wait delays."),
                QStringLiteral("Open Performance to identify which subsystem is bottlenecked."),
                QVariantMap{{QStringLiteral("cpuSome10"), cpuSome10},
                            {QStringLiteral("memSome10"), memSome10},
                            {QStringLiteral("ioSome10"), ioSome10}},
                QStringLiteral("performance"),
                {},
                {},
                now,
            });
        }
        psi.statusText = statusLabel(psi.status);
    }
    snapshot.psiSummary = psi;

    // ── 4. Storage ──────────────────────────────────────────────────────────
    HealthMetricSummary storage;
    storage.key = QStringLiteral("storage");
    storage.label = QStringLiteral("Storage");
    if (!perf.available || !perf.sampled || perf.storageTotalBytes <= 0) {
        storage.available = false;
        storage.status = perf.available ? HealthStatus::Scanning : HealthStatus::Unavailable;
        storage.statusText = statusLabel(storage.status);
        storage.valueText = QStringLiteral("—");
        storage.detailText = QStringLiteral("Storage telemetry unavailable");
    } else {
        storage.available = true;
        storage.status = HealthStatus::Healthy;
        storage.valueText = QStringLiteral("%1%").arg(qRound(perf.storageUsage));
        storage.detailText = QStringLiteral("%1 / %2")
            .arg(formatBytes(perf.storageUsedBytes), formatBytes(perf.storageTotalBytes));

        if (perf.storageUsage >= 97.0) {
            storage.status = HealthStatus::Critical;
            snapshot.issues.append(DiagnosticIssue{
                QStringLiteral("storage.full.critical"),
                QStringLiteral("Disk space is critically low"),
                QStringLiteral("storage"),
                DiagnosticSeverity::Critical,
                EvidenceLevel::Confirmed,
                QStringLiteral("Mounted storage is %1% full (%2 used of %3).")
                    .arg(qRound(perf.storageUsage))
                    .arg(formatBytes(perf.storageUsedBytes), formatBytes(perf.storageTotalBytes)),
                QStringLiteral("Running out of disk space can prevent logins, package updates, and journal logging."),
                QStringLiteral("Free up disk space by clearing caches, old logs, or large unused files."),
                QVariantMap{{QStringLiteral("storageUsage"), perf.storageUsage}},
                QStringLiteral("performance"),
                {},
                {},
                now,
            });
        } else if (perf.storageUsage >= 90.0) {
            storage.status = HealthStatus::Warning;
            snapshot.issues.append(DiagnosticIssue{
                QStringLiteral("storage.low.warning"),
                QStringLiteral("Disk space is running low"),
                QStringLiteral("storage"),
                DiagnosticSeverity::Warning,
                EvidenceLevel::Confirmed,
                QStringLiteral("Mounted storage is %1% full.").arg(qRound(perf.storageUsage)),
                QStringLiteral("Low free space can degrade filesystem performance and block system updates."),
                QStringLiteral("Review disk usage and remove unnecessary files."),
                QVariantMap{{QStringLiteral("storageUsage"), perf.storageUsage}},
                QStringLiteral("performance"),
                {},
                {},
                now,
            });
        }
        storage.statusText = statusLabel(storage.status);
    }
    snapshot.storageSummary = storage;

    // ── 5. GPU ──────────────────────────────────────────────────────────────
    HealthMetricSummary gpu;
    gpu.key = QStringLiteral("gpu");
    gpu.label = QStringLiteral("GPU");
    if (!perf.available || !perf.sampled) {
        gpu.available = false;
        gpu.status = perf.available ? HealthStatus::Scanning : HealthStatus::Unavailable;
        gpu.statusText = statusLabel(gpu.status);
        gpu.valueText = QStringLiteral("—");
        gpu.detailText = QStringLiteral("Waiting for sample…");
    } else if (!perf.gpuAvailable) {
        gpu.available = false;
        gpu.status = HealthStatus::Unavailable;
        gpu.statusText = statusLabel(gpu.status);
        gpu.valueText = QStringLiteral("Unavailable");
        gpu.detailText = QStringLiteral("No GPU telemetry exposed");
    } else {
        gpu.available = true;
        gpu.status = HealthStatus::Healthy;
        gpu.valueText = QStringLiteral("%1%").arg(qRound(perf.gpuUsage));
        QStringList details;
        if (!perf.gpuName.isEmpty())
            details << perf.gpuName;
        if (perf.gpuTemperature > 0.0)
            details << QStringLiteral("%1 °C").arg(qRound(perf.gpuTemperature));
        gpu.detailText = details.isEmpty() ? QStringLiteral("Active") : details.join(QStringLiteral(" · "));
        gpu.statusText = statusLabel(gpu.status);
    }
    snapshot.gpuSummary = gpu;

    // ── 6. Services ─────────────────────────────────────────────────────────
    HealthMetricSummary svc;
    svc.key = QStringLiteral("services");
    svc.label = QStringLiteral("Services");
    if (!services.queried) {
        svc.available = false;
        svc.status = HealthStatus::Scanning;
        svc.statusText = statusLabel(svc.status);
        svc.valueText = QStringLiteral("—");
        svc.detailText = QStringLiteral("Auditing systemd units…");
    } else if (!services.available) {
        svc.available = false;
        svc.status = HealthStatus::Unavailable;
        svc.statusText = statusLabel(svc.status);
        svc.valueText = QStringLiteral("Unavailable");
        svc.detailText = QStringLiteral("systemd unit status unavailable");
    } else {
        svc.available = true;
        svc.valueText = QStringLiteral("%1 / %2").arg(services.healthyCount).arg(services.totalCount);
        if (services.failedCount > 0) {
            svc.status = HealthStatus::Critical;
            svc.detailText = QStringLiteral("%1 failed, %2 warnings")
                .arg(services.failedCount)
                .arg(services.warningCount);
        } else if (services.warningCount > 0) {
            svc.status = HealthStatus::Warning;
            svc.detailText = QStringLiteral("%1 need review").arg(services.warningCount);
        } else {
            svc.status = HealthStatus::Healthy;
            svc.detailText = QStringLiteral("All audited services normal");
        }
        svc.statusText = statusLabel(svc.status);
    }
    snapshot.servicesSummary = svc;

    // Append service audit and crash/extra issues
    snapshot.issues.append(serviceIssues);
    snapshot.issues.append(extraIssues);

    // Sort issues: Critical first, then Warning, then Info
    std::sort(snapshot.issues.begin(), snapshot.issues.end(), [](const DiagnosticIssue &a, const DiagnosticIssue &b) {
        if (a.severity != b.severity)
            return static_cast<int>(a.severity) > static_cast<int>(b.severity);
        return a.title.localeAwareCompare(b.title) < 0;
    });

    for (const DiagnosticIssue &issue : std::as_const(snapshot.issues)) {
        switch (issue.severity) {
        case DiagnosticSeverity::Critical: ++snapshot.criticalCount; break;
        case DiagnosticSeverity::Warning:  ++snapshot.warningCount; break;
        case DiagnosticSeverity::Info:     ++snapshot.infoCount; break;
        }
    }

    // ── Overall Status & Headline ───────────────────────────────────────────
    if (!perf.available && !services.available) {
        snapshot.status = HealthStatus::Unavailable;
        snapshot.statusText = QStringLiteral("Unavailable");
        snapshot.headline = QStringLiteral("System telemetry is unavailable");
        snapshot.summary = QStringLiteral("Neither performance counters nor systemd service status could be read.");
    } else if (!perf.sampled && !services.queried) {
        snapshot.status = HealthStatus::Scanning;
        snapshot.statusText = QStringLiteral("Scanning");
        snapshot.headline = QStringLiteral("Scanning system health…");
        snapshot.summary = QStringLiteral("Collecting initial metrics and service audit data.");
    } else if (snapshot.criticalCount > 0) {
        snapshot.status = HealthStatus::Critical;
        snapshot.statusText = QStringLiteral("Critical");
        snapshot.headline = QStringLiteral("Critical system issues detected");
        snapshot.summary = QStringLiteral("%1 critical and %2 warning issue(s) require attention.")
            .arg(snapshot.criticalCount)
            .arg(snapshot.warningCount);
    } else if (snapshot.warningCount > 0) {
        snapshot.status = HealthStatus::Warning;
        snapshot.statusText = QStringLiteral("Warning");
        snapshot.headline = QStringLiteral("System needs review");
        snapshot.summary = QStringLiteral("%1 warning(s) detected; no critical failures.")
            .arg(snapshot.warningCount);
    } else {
        snapshot.status = HealthStatus::Healthy;
        snapshot.statusText = QStringLiteral("Healthy");
        snapshot.headline = QStringLiteral("Your system looks healthy");
        snapshot.summary = QStringLiteral("No critical issues or warnings detected across monitored subsystems.");
    }

    return snapshot;
}

} // namespace MeoDiagnostics
