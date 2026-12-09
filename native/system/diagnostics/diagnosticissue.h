#pragma once

#include <QDateTime>
#include <QMetaType>
#include <QString>
#include <QVariantMap>

namespace MeoDiagnostics {

enum class DiagnosticSeverity {
    Info = 0,
    Warning,
    Critical,
};

enum class EvidenceLevel {
    Confirmed = 0,
    Suspected,
    Unavailable,
};

struct DiagnosticIssue {
    QString id;
    QString title;
    QString category; // "cpu", "memory", "psi", "storage", "gpu", "service", "system"
    DiagnosticSeverity severity = DiagnosticSeverity::Info;
    EvidenceLevel evidenceLevel = EvidenceLevel::Confirmed;

    // Every warning/critical issue answers: What happened? Why does it matter? What can I do?
    QString whatHappened;
    QString whyItMatters;
    QString whatToDo;

    QVariantMap evidence;
    QString targetPage;  // "services", "performance", "processes", etc.
    QString targetUnit;  // optional systemd unit
    QString targetScope; // optional "user" or "system"
    QDateTime timestamp;
};

inline QString severityToString(DiagnosticSeverity severity)
{
    switch (severity) {
    case DiagnosticSeverity::Info:
        return QStringLiteral("info");
    case DiagnosticSeverity::Warning:
        return QStringLiteral("warning");
    case DiagnosticSeverity::Critical:
        return QStringLiteral("critical");
    }
    return QStringLiteral("info");
}

inline QString evidenceLevelToString(EvidenceLevel level)
{
    switch (level) {
    case EvidenceLevel::Confirmed:
        return QStringLiteral("confirmed");
    case EvidenceLevel::Suspected:
        return QStringLiteral("suspected");
    case EvidenceLevel::Unavailable:
        return QStringLiteral("unavailable");
    }
    return QStringLiteral("confirmed");
}

} // namespace MeoDiagnostics

Q_DECLARE_METATYPE(MeoDiagnostics::DiagnosticSeverity)
Q_DECLARE_METATYPE(MeoDiagnostics::EvidenceLevel)
Q_DECLARE_METATYPE(MeoDiagnostics::DiagnosticIssue)
