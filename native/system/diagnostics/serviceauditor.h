#pragma once

#include "diagnosticengine.h"
#include "diagnosticissue.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVector>

class QProcess;

namespace MeoDiagnostics {

enum class ServiceHealthState {
    Healthy = 0,
    Inactive,
    Warning,
    Failed,
};

struct ServiceAuditEntry {
    QString unit;
    QString scope; // "user" or "system"
    QString activeState;
    QString subState;
    QString description;
    bool actionable = false;

    QString result;
    int execMainCode = 0;
    int execMainStatus = 0;
    qint64 restartCount = -1;
    qint64 memoryCurrentBytes = -1;
    qint64 tasksCurrent = -1;
    double cpuUsageSeconds = -1.0;
    qint64 timeoutStopUsec = -1;

    ServiceHealthState healthState = ServiceHealthState::Healthy;
    QString healthLabel; // "Healthy", "Inactive", "Restarting", "Timeout", "Failed", "Memory Growth"
    QString summary;
    QList<DiagnosticIssue> issues;
};

class ServiceAuditor final : public QObject
{
    Q_OBJECT
public:
    explicit ServiceAuditor(QObject *parent = nullptr);
    ~ServiceAuditor() override;

    // Updates the base service list (from TaskManagerController::services())
    // and optionally triggers an async `systemctl show` batch query for
    // deeper properties (NRestarts, Result, ExecMainStatus, MemoryCurrent, TasksCurrent).
    void updateFromServices(const QVariantList &services, bool servicesAvailable, bool fetchDetails = true);
    void cancelPending();

    bool queried() const { return m_queried; }
    bool available() const { return m_available; }
    bool auditing() const { return m_pendingQueries > 0; }

    QList<ServiceAuditEntry> entries() const { return m_entries; }
    ServiceAuditEntry entryFor(const QString &unit, const QString &scope) const;
    ServicesOverviewInput overview() const;
    QList<DiagnosticIssue> issues() const { return m_issues; }

    // Pure evaluation helper (also used by unit tests).
    static ServiceAuditEntry evaluateEntry(const ServiceAuditEntry &input,
                                           const QVector<qint64> &memoryHistoryBytes = {});

Q_SIGNALS:
    void auditUpdated();

private:
    struct ServiceKey {
        QString scope;
        QString unit;
        bool operator==(const ServiceKey &other) const
        {
            return scope == other.scope && unit == other.unit;
        }
    };
    friend size_t qHash(const ServiceKey &key, size_t seed = 0) noexcept
    {
        return qHashMulti(seed, key.scope, key.unit);
    }

    void queryScopeProperties(const QString &scope, const QStringList &units);
    void applyPropertyMap(const QString &scope, const QHash<QString, QVariantMap> &propsByUnit);
    void rebuildResults();

    bool m_queried = false;
    bool m_available = false;
    int m_pendingQueries = 0;
    quint64 m_generation = 0;

    QList<ServiceAuditEntry> m_baseEntries;
    QHash<ServiceKey, QVariantMap> m_cachedProps;
    QHash<ServiceKey, QVector<qint64>> m_memoryHistory;
    QList<ServiceAuditEntry> m_entries;
    QHash<ServiceKey, ServiceAuditEntry> m_entryByKey;
    QList<DiagnosticIssue> m_issues;
    QList<QProcess *> m_activeProcesses;
};

} // namespace MeoDiagnostics
