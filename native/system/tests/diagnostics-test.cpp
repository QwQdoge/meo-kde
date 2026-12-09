#include "diagnostics/diagnosticscontroller.h"
#include "diagnostics/diagnosticengine.h"
#include "diagnostics/serviceauditor.h"
#include "performancecontroller.h"
#include "taskmanagercontroller.h"

#include <QStandardPaths>
#include <QTest>
#include <unistd.h>

using namespace MeoDiagnostics;

class DiagnosticsTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    void engineReportsUnavailableTelemetryHonesty()
    {
        PerformanceInput perf;
        perf.available = false;
        perf.sampled = false;

        ServicesOverviewInput svc;
        svc.available = false;
        svc.queried = true;

        const auto snap = DiagnosticEngine::evaluate(perf, svc, {});
        QCOMPARE(snap.status, HealthStatus::Unavailable);
        QCOMPARE(snap.cpuSummary.status, HealthStatus::Unavailable);
        QCOMPARE(snap.psiSummary.status, HealthStatus::Unavailable);
        QCOMPARE(snap.gpuSummary.status, HealthStatus::Unavailable);
        QCOMPARE(snap.servicesSummary.status, HealthStatus::Unavailable);
    }

    void engineEvaluatesHealthyAndPressureStates()
    {
        PerformanceInput perf;
        perf.available = true;
        perf.sampled = true;
        perf.cpuUsage = 18.0;
        perf.cpuTemperature = 48.0;
        perf.loadAverage1 = 0.6;
        perf.logicalCores = 8;
        perf.memoryUsage = 42.0;
        perf.memoryUsedBytes = 6LL * 1024 * 1024 * 1024;
        perf.memoryTotalBytes = 16LL * 1024 * 1024 * 1024;
        perf.memoryAvailableBytes = 10LL * 1024 * 1024 * 1024;
        perf.storageUsage = 55.0;
        perf.storageUsedBytes = 110LL * 1024 * 1024 * 1024;
        perf.storageTotalBytes = 200LL * 1024 * 1024 * 1024;
        perf.pressure = QVariantMap{
            {QStringLiteral("available"), true},
            {QStringLiteral("cpu"), QVariantMap{{QStringLiteral("someAvg10"), 0.5}}},
            {QStringLiteral("memory"), QVariantMap{{QStringLiteral("someAvg10"), 0.0}, {QStringLiteral("fullAvg10"), 0.0}}},
            {QStringLiteral("io"), QVariantMap{{QStringLiteral("someAvg10"), 0.2}}},
        };

        ServicesOverviewInput svc;
        svc.available = true;
        svc.queried = true;
        svc.totalCount = 40;
        svc.healthyCount = 40;

        const auto healthy = DiagnosticEngine::evaluate(perf, svc, {});
        QCOMPARE(healthy.status, HealthStatus::Healthy);
        QVERIFY(healthy.issues.isEmpty());
        QCOMPARE(healthy.psiSummary.status, HealthStatus::Healthy);

        // Now simulate severe memory pressure + thermal warning
        perf.cpuTemperature = 88.0;
        perf.memoryUsage = 96.0;
        perf.pressure[QStringLiteral("memory")] = QVariantMap{
            {QStringLiteral("someAvg10"), 22.0},
            {QStringLiteral("fullAvg10"), 7.5},
        };

        const auto stressed = DiagnosticEngine::evaluate(perf, svc, {});
        QCOMPARE(stressed.status, HealthStatus::Critical);
        QVERIFY(stressed.criticalCount >= 1);
        QVERIFY(stressed.warningCount >= 1);
        for (const auto &issue : stressed.issues) {
            QVERIFY(!issue.whatHappened.isEmpty());
            QVERIFY(!issue.whyItMatters.isEmpty());
            QVERIFY(!issue.whatToDo.isEmpty());
        }
    }

    void serviceAuditorDetectsFailuresTimeoutsRestartsAndSuspectedGrowth()
    {
        ServiceAuditEntry failed;
        failed.unit = QStringLiteral("broken.service");
        failed.scope = QStringLiteral("system");
        failed.activeState = QStringLiteral("failed");
        failed.subState = QStringLiteral("failed");
        failed.result = QStringLiteral("exit-code");
        failed.execMainStatus = 2;
        failed.actionable = false;

        const auto failedOut = ServiceAuditor::evaluateEntry(failed);
        QCOMPARE(failedOut.healthState, ServiceHealthState::Failed);
        QCOMPARE(failedOut.issues.size(), 1);
        QCOMPARE(failedOut.issues.first().severity, DiagnosticSeverity::Critical);
        QCOMPARE(failedOut.issues.first().evidenceLevel, EvidenceLevel::Confirmed);
        QVERIFY(failedOut.issues.first().whatHappened.contains(QStringLiteral("exit status: 2")));

        ServiceAuditEntry timeout;
        timeout.unit = QStringLiteral("slow-stop.service");
        timeout.scope = QStringLiteral("user");
        timeout.activeState = QStringLiteral("active");
        timeout.result = QStringLiteral("timeout");
        timeout.actionable = true;

        const auto timeoutOut = ServiceAuditor::evaluateEntry(timeout);
        QCOMPARE(timeoutOut.healthState, ServiceHealthState::Warning);
        QCOMPARE(timeoutOut.issues.size(), 1);
        QCOMPARE(timeoutOut.issues.first().evidenceLevel, EvidenceLevel::Confirmed);

        ServiceAuditEntry restarting;
        restarting.unit = QStringLiteral("flaky.service");
        restarting.scope = QStringLiteral("user");
        restarting.activeState = QStringLiteral("active");
        restarting.restartCount = 4;

        const auto restartOut = ServiceAuditor::evaluateEntry(restarting);
        QCOMPARE(restartOut.healthState, ServiceHealthState::Warning);
        QCOMPARE(restartOut.issues.size(), 1);

        ServiceAuditEntry leaky;
        leaky.unit = QStringLiteral("growing.service");
        leaky.scope = QStringLiteral("user");
        leaky.activeState = QStringLiteral("active");
        const QVector<qint64> memHistory{
            50LL * 1024 * 1024,
            65LL * 1024 * 1024,
            80LL * 1024 * 1024,
            95LL * 1024 * 1024,
            110LL * 1024 * 1024,
            130LL * 1024 * 1024,
        };
        const auto leakyOut = ServiceAuditor::evaluateEntry(leaky, memHistory);
        QCOMPARE(leakyOut.healthState, ServiceHealthState::Warning);
        QCOMPARE(leakyOut.issues.size(), 1);
        QCOMPARE(leakyOut.issues.first().evidenceLevel, EvidenceLevel::Suspected);
    }

    void rejectsSystemServiceActionForUnprivilegedUser()
    {
        if (::geteuid() == 0)
            QSKIP("Running as root; unprivileged system service guard does not apply.");

        TaskManagerController tasks;
        tasks.serviceAction(QStringLiteral("systemd-journald.service"),
                            QStringLiteral("restart"),
                            QStringLiteral("system"));
        QVERIFY(!tasks.actionError().isEmpty());
        QVERIFY(tasks.actionError().contains(QStringLiteral("administrator privileges")));
    }

    void controllerLifecycleStopsSubscriptionsWhenInactive()
    {
        PerformanceController perf;
        TaskManagerController tasks;
        DiagnosticsController diag(&perf, &tasks);

        QVERIFY(!perf.monitoring());
        QVERIFY(!tasks.monitoring());

        diag.setActive(true);
        QVERIFY(perf.monitoring());
        QVERIFY(tasks.monitoring());

        diag.setActive(false);
        QVERIFY(!perf.monitoring());
        QVERIFY(!tasks.monitoring());
    }
};

QTEST_GUILESS_MAIN(DiagnosticsTest)

#include "diagnostics-test.moc"
