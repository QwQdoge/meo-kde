#pragma once

#include "diagnosticissue.h"

#include <QDateTime>
#include <QList>
#include <QString>

namespace MeoDiagnostics {

enum class HealthStatus {
    Healthy = 0,
    Warning,
    Critical,
    Unavailable,
    Scanning,
};

struct HealthMetricSummary {
    QString key;        // "cpu", "memory", "services", "psi", "gpu", "storage"
    QString label;
    HealthStatus status = HealthStatus::Unavailable;
    QString statusText; // Explicit non-color status text ("Normal", "Warning", "Critical", "Unavailable")
    QString valueText;
    QString detailText;
    bool available = false;
};

struct SystemHealthSnapshot {
    HealthStatus status = HealthStatus::Scanning;
    QString statusText;
    QString headline;
    QString summary;
    QDateTime lastScan;

    int criticalCount = 0;
    int warningCount = 0;
    int infoCount = 0;

    HealthMetricSummary cpuSummary;
    HealthMetricSummary memorySummary;
    HealthMetricSummary psiSummary;
    HealthMetricSummary servicesSummary;
    HealthMetricSummary gpuSummary;
    HealthMetricSummary storageSummary;

    QList<DiagnosticIssue> issues;
};

inline QString healthStatusToString(HealthStatus status)
{
    switch (status) {
    case HealthStatus::Healthy:
        return QStringLiteral("healthy");
    case HealthStatus::Warning:
        return QStringLiteral("warning");
    case HealthStatus::Critical:
        return QStringLiteral("critical");
    case HealthStatus::Unavailable:
        return QStringLiteral("unavailable");
    case HealthStatus::Scanning:
        return QStringLiteral("scanning");
    }
    return QStringLiteral("unavailable");
}

} // namespace MeoDiagnostics

Q_DECLARE_METATYPE(MeoDiagnostics::HealthStatus)
Q_DECLARE_METATYPE(MeoDiagnostics::HealthMetricSummary)
Q_DECLARE_METATYPE(MeoDiagnostics::SystemHealthSnapshot)
