#pragma once

#include "diagnosticengine.h"
#include "serviceauditor.h"
#include "systemhealth.h"

#include <QObject>
#include <QTimer>

class PerformanceController;
class QProcess;
class TaskManagerController;

namespace MeoDiagnostics {

class DiagnosticsController final : public QObject
{
    Q_OBJECT
public:
    explicit DiagnosticsController(PerformanceController *perf,
                                   TaskManagerController *tasks,
                                   QObject *parent = nullptr);
    ~DiagnosticsController() override;

    void setActive(bool active);
    bool isActive() const { return m_active; }

    void scanNow();

    SystemHealthSnapshot snapshot() const { return m_snapshot; }
    ServiceAuditor *serviceAuditor() const { return m_auditor; }

Q_SIGNALS:
    void healthChanged();

private:
    void onServicesChanged();
    void onMetricsChanged();
    void queryRecentCrashes();
    void cancelCrashQuery();
    void evaluateNow();

    PerformanceController *m_perf = nullptr;
    TaskManagerController *m_tasks = nullptr;
    ServiceAuditor *m_auditor = nullptr;
    QProcess *m_crashProcess = nullptr;
    QList<DiagnosticIssue> m_crashIssues;

    bool m_active = false;
    bool m_hasMetrics = false;
    SystemHealthSnapshot m_snapshot;
    QTimer m_evalDebounce;
};

} // namespace MeoDiagnostics
