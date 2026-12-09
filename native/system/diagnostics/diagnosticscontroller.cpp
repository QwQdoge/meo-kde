#include "diagnosticscontroller.h"

#include "../performancecontroller.h"
#include "../taskmanagercontroller.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

namespace MeoDiagnostics {

namespace {

const QString kPerfClientId = QStringLiteral("native-diagnostics-perf");
const QString kTaskClientId = QStringLiteral("native-diagnostics-tasks");

} // namespace

DiagnosticsController::DiagnosticsController(PerformanceController *perf,
                                             TaskManagerController *tasks,
                                             QObject *parent)
    : QObject(parent)
    , m_perf(perf)
    , m_tasks(tasks)
    , m_auditor(new ServiceAuditor(this))
{
    m_evalDebounce.setSingleShot(true);
    m_evalDebounce.setInterval(120);
    connect(&m_evalDebounce, &QTimer::timeout, this, &DiagnosticsController::evaluateNow);

    if (m_perf) {
        connect(m_perf, &PerformanceController::metricsChanged,
                this, &DiagnosticsController::onMetricsChanged);
    }
    if (m_tasks) {
        connect(m_tasks, &TaskManagerController::servicesChanged,
                this, &DiagnosticsController::onServicesChanged);
    }
    connect(m_auditor, &ServiceAuditor::auditUpdated, this, [this] {
        m_evalDebounce.start();
    });

    evaluateNow();
}

DiagnosticsController::~DiagnosticsController()
{
    setActive(false);
}

void DiagnosticsController::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;

    if (!m_active) {
        m_evalDebounce.stop();
        m_auditor->cancelPending();
        cancelCrashQuery();
        if (m_perf)
            m_perf->unsubscribe(kPerfClientId);
        if (m_tasks)
            m_tasks->unsubscribe(kTaskClientId);
        return;
    }

    if (m_perf) {
        m_perf->subscribe(kPerfClientId, {
            QStringLiteral("cpu"),
            QStringLiteral("memory"),
            QStringLiteral("disk"),
            QStringLiteral("gpu"),
            QStringLiteral("system"),
        });
    }
    if (m_tasks) {
        m_tasks->subscribe(kTaskClientId, {QStringLiteral("services")});
    }
    scanNow();
}

void DiagnosticsController::scanNow()
{
    if (m_perf)
        m_perf->refreshNow();
    if (m_tasks)
        m_tasks->refreshServices();
    queryRecentCrashes();
    evaluateNow();
}

void DiagnosticsController::cancelCrashQuery()
{
    if (!m_crashProcess)
        return;
    m_crashProcess->disconnect(this);
    if (m_crashProcess->state() != QProcess::NotRunning) {
        m_crashProcess->kill();
        m_crashProcess->waitForFinished(200);
    }
    m_crashProcess->deleteLater();
    m_crashProcess = nullptr;
}

void DiagnosticsController::queryRecentCrashes()
{
    const QString coredumpctl = QStandardPaths::findExecutable(QStringLiteral("coredumpctl"));
    if (coredumpctl.isEmpty() || m_crashProcess)
        return;

    m_crashProcess = new QProcess(this);
    m_crashProcess->setProgram(coredumpctl);
    m_crashProcess->setArguments({
        QStringLiteral("list"),
        QStringLiteral("--json=short"),
        QStringLiteral("-n"),
        QStringLiteral("5"),
        QStringLiteral("--no-pager"),
    });
    m_crashProcess->setStandardErrorFile(QProcess::nullDevice());

    connect(m_crashProcess, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus status) {
        QProcess *proc = m_crashProcess;
        m_crashProcess = nullptr;
        if (!proc)
            return;

        QList<DiagnosticIssue> found;
        if (status == QProcess::NormalExit && exitCode == 0) {
            const QJsonDocument doc = QJsonDocument::fromJson(proc->readAllStandardOutput());
            const QJsonArray arr = doc.array();
            const QDateTime now = QDateTime::currentDateTime();
            const QDateTime cutoff = now.addDays(-1);

            for (const QJsonValue &val : arr) {
                const QJsonObject obj = val.toObject();
                const qint64 usec = obj.value(QStringLiteral("time")).toVariant().toLongLong();
                const QDateTime when = QDateTime::fromMSecsSinceEpoch(usec / 1000);
                if (!when.isValid() || when < cutoff)
                    continue;

                const QString exe = obj.value(QStringLiteral("exe")).toString();
                const QString base = QFileInfo(exe).fileName().isEmpty() ? exe : QFileInfo(exe).fileName();
                const int sig = obj.value(QStringLiteral("sig")).toInt();
                const qint64 pid = obj.value(QStringLiteral("pid")).toVariant().toLongLong();

                found.append(DiagnosticIssue{
                    QStringLiteral("crash.%1.%2").arg(base).arg(pid),
                    QStringLiteral("Application crash recorded: %1").arg(base),
                    QStringLiteral("crash"),
                    DiagnosticSeverity::Warning,
                    EvidenceLevel::Confirmed,
                    QStringLiteral("%1 (PID %2) crashed with signal %3 at %4.")
                        .arg(exe.isEmpty() ? base : exe)
                        .arg(pid)
                        .arg(sig)
                        .arg(when.toString(QStringLiteral("yyyy-MM-dd HH:mm"))),
                    QStringLiteral("Crashes indicate an unexpected termination and may leave unsaved work or degraded background features."),
                    QStringLiteral("Open KDE Crash Viewer (DrKonqi) to inspect the coredump and stack trace."),
                    QVariantMap{{QStringLiteral("exe"), exe}, {QStringLiteral("pid"), pid}, {QStringLiteral("sig"), sig}},
                    QStringLiteral("drkonqi"),
                    {},
                    {},
                    when,
                });
                break; // Surface the most recent 24h crash in Health overview
            }
        }
        proc->deleteLater();
        m_crashIssues = found;
        if (m_active)
            m_evalDebounce.start();
    });
    m_crashProcess->start();
    QTimer::singleShot(3000, m_crashProcess, [this]() {
        if (m_crashProcess && m_crashProcess->state() != QProcess::NotRunning)
            m_crashProcess->kill();
    });
}

void DiagnosticsController::onMetricsChanged()
{
    m_hasMetrics = true;
    if (m_active)
        m_evalDebounce.start();
}

void DiagnosticsController::onServicesChanged()
{
    if (!m_tasks || m_tasks->serviceQuerying())
        return;
    m_auditor->updateFromServices(m_tasks->services(), m_tasks->servicesAvailable(), m_active);
    if (m_active)
        m_evalDebounce.start();
}

void DiagnosticsController::evaluateNow()
{
    PerformanceInput perfInput;
    if (m_perf) {
        perfInput.available = m_perf->available();
        perfInput.sampled = m_hasMetrics || m_perf->memoryTotalBytes() > 0;
        perfInput.cpuUsage = m_perf->cpuUsage();
        perfInput.cpuTemperature = m_perf->cpuTemperature();
        perfInput.loadAverage1 = m_perf->loadAverage1();
        perfInput.logicalCores = m_perf->logicalCores();

        perfInput.memoryUsage = m_perf->memoryUsage();
        perfInput.memoryUsedBytes = m_perf->memoryUsedBytes();
        perfInput.memoryTotalBytes = m_perf->memoryTotalBytes();
        perfInput.memoryAvailableBytes = m_perf->memoryAvailableBytes();
        perfInput.swapUsedBytes = m_perf->swapUsedBytes();
        perfInput.swapTotalBytes = m_perf->swapTotalBytes();
        perfInput.pressure = m_perf->pressure();

        perfInput.storageUsage = m_perf->storageUsage();
        perfInput.storageUsedBytes = m_perf->storageUsedBytes();
        perfInput.storageTotalBytes = m_perf->storageTotalBytes();

        perfInput.gpuAvailable = !m_perf->gpus().isEmpty() || m_perf->gpuMemoryTotalBytes() > 0;
        perfInput.gpuName = m_perf->gpuName();
        perfInput.gpuUsage = m_perf->gpuUsage();
        perfInput.gpuTemperature = m_perf->gpuTemperature();
        perfInput.gpuMemoryUsedBytes = m_perf->gpuMemoryUsedBytes();
        perfInput.gpuMemoryTotalBytes = m_perf->gpuMemoryTotalBytes();
    }

    m_snapshot = DiagnosticEngine::evaluate(perfInput,
                                            m_auditor->overview(),
                                            m_auditor->issues(),
                                            m_crashIssues);
    Q_EMIT healthChanged();
}

} // namespace MeoDiagnostics
