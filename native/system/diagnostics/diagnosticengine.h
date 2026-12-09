#pragma once

#include "systemhealth.h"

#include <QList>
#include <QVariantMap>

namespace MeoDiagnostics {

struct PerformanceInput {
    bool available = false;
    bool sampled = false;

    double cpuUsage = 0.0;       // 0-100
    double cpuTemperature = 0.0; // Celsius, <= 0 if unavailable
    double loadAverage1 = 0.0;
    int logicalCores = 1;

    double memoryUsage = 0.0; // 0-100
    qint64 memoryUsedBytes = 0;
    qint64 memoryTotalBytes = 0;
    qint64 memoryAvailableBytes = 0;
    qint64 swapUsedBytes = 0;
    qint64 swapTotalBytes = 0;

    QVariantMap pressure; // { available, cpu: {someAvg10}, memory: {someAvg10, fullAvg10}, io: {someAvg10, fullAvg10} }

    double storageUsage = 0.0; // 0-100
    qint64 storageUsedBytes = 0;
    qint64 storageTotalBytes = 0;

    bool gpuAvailable = false;
    QString gpuName;
    double gpuUsage = 0.0;
    double gpuTemperature = 0.0;
    qint64 gpuMemoryUsedBytes = 0;
    qint64 gpuMemoryTotalBytes = 0;
};

struct ServicesOverviewInput {
    bool available = false;
    bool queried = false;
    int totalCount = 0;
    int healthyCount = 0;
    int failedCount = 0;
    int warningCount = 0;
};

class DiagnosticEngine
{
public:
    static SystemHealthSnapshot evaluate(const PerformanceInput &perf,
                                         const ServicesOverviewInput &services,
                                         const QList<DiagnosticIssue> &serviceIssues,
                                         const QList<DiagnosticIssue> &extraIssues = {},
                                         const QDateTime &now = QDateTime::currentDateTime());
};

} // namespace MeoDiagnostics
