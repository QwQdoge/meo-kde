#include "service.h"
#include "installer.h"

#include <KIO/ApplicationLauncherJob>
#include <KService>
#include <PulseAudioQt/Context>
#include <PulseAudioQt/Server>
#include <PulseAudioQt/Sink>

#include <QDBusMessage>
#include <QDBusInterface>
#include <QDBusReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>

RouterService::RouterService(QObject *parent) : QObject(parent)
{
    connect(&m_router, &Router::requestChanged, this, &RouterService::RequestStateChanged);
    connect(&m_router, &Router::confirmationRequired, this, &RouterService::ActionRequiresConfirmation);
    QDBusConnection::sessionBus().connect(QStringLiteral("org.meo.Accounts1"),
        QStringLiteral("/org/meo/Accounts1"), QStringLiteral("org.meo.Accounts1"),
        QStringLiteral("requestChanged"), &m_accountSignals,
        SLOT(onChanged(QString,QString,QVariantMap)));
    connect(&m_accountSignals, &AccountSignalReceiver::changed, this,
            &RouterService::handleAccountResult);
    // Start asynchronous audio discovery before exposing capabilities. Otherwise
    // the first volume request creates the context and observes an empty sink.
    PulseAudioQt::Context::instance();
    auto *expiryTimer = new QTimer(this);
    expiryTimer->setInterval(1000);
    connect(expiryTimer, &QTimer::timeout, &m_router, [this] { m_router.expirePending(); });
    connect(expiryTimer, &QTimer::timeout, this, [this] {
        const auto now = QDateTime::currentDateTimeUtc();
        for (auto it = m_intents.begin(); it != m_intents.end();) {
            if (it->created.addSecs(900) < now) {
                m_intentByAccountRequest.remove(it->accountRequestId);
                it = m_intents.erase(it);
            } else {
                ++it;
            }
        }
    });
    expiryTimer->start();

    Router::Capability launch;
    launch.id = QStringLiteral("org.meo.application.launch");
    launch.title = QStringLiteral("Open application");
    launch.effect = Router::Effect::Session;
    launch.arguments = {{QStringLiteral("desktopId"), QMetaType::QString}};
    launch.dispatch = [this](const QString &requestId, const QVariantMap &arguments) {
        launchDesktop(requestId, arguments.value(QStringLiteral("desktopId")).toString());
    };
    m_router.addCapability(std::move(launch));

    Router::Capability settings;
    settings.id = QStringLiteral("org.meo.settings.openPage");
    settings.title = QStringLiteral("Open settings page");
    settings.owner = QStringLiteral("org.meo.settings");
    settings.effect = Router::Effect::Session;
    settings.arguments = {{QStringLiteral("page"), QMetaType::QString}};
    settings.dispatch = [this](const QString &requestId, const QVariantMap &arguments) {
        static const QSet<QString> pages{
            QStringLiteral("home"), QStringLiteral("wifi"), QStringLiteral("bluetooth"),
            QStringLiteral("sound"), QStringLiteral("display"), QStringLiteral("power"),
            QStringLiteral("notifications"), QStringLiteral("accounts"), QStringLiteral("storage"),
            QStringLiteral("updates"), QStringLiteral("applications"), QStringLiteral("appearance"),
            QStringLiteral("privacy"), QStringLiteral("recovery")};
        const QString page = arguments.value(QStringLiteral("page")).toString().trimmed();
        if (!pages.contains(page)) {
            m_router.complete(requestId, false, QStringLiteral("Unknown settings page"));
            return;
        }
        const QString settingsBin = QStandardPaths::findExecutable(QStringLiteral("meo-settings"));
        if (!settingsBin.isEmpty()) {
            const bool started = QProcess::startDetached(settingsBin, {QStringLiteral("--route"), page});
            m_router.complete(requestId, started,
                started ? QStringLiteral("Opened settings page %1").arg(page)
                        : QStringLiteral("Failed to launch Meo Settings"));
            return;
        }
        launchDesktop(requestId, QStringLiteral("org.meo.settings.%1.desktop").arg(page));
    };
    m_router.addCapability(std::move(settings));

    Router::Capability storeDetails;
    storeDetails.id = QStringLiteral("org.meo.store.openDetails");
    storeDetails.title = QStringLiteral("Open app details in OmniStore");
    storeDetails.owner = QStringLiteral("org.meo.OmniStore");
    storeDetails.impact = QStringLiteral("Opens OmniStore on the app page; installation still requires confirmation in OmniStore.");
    storeDetails.effect = Router::Effect::Session;
    storeDetails.arguments = {{QStringLiteral("packageId"), QMetaType::QString}};
    storeDetails.dispatch = [this](const QString &requestId, const QVariantMap &arguments) {
        static const QRegularExpression validPkg(QStringLiteral("^[A-Za-z0-9_.+-]{1,128}$"));
        const QString pkg = arguments.value(QStringLiteral("packageId")).toString().trimmed();
        if (!validPkg.match(pkg).hasMatch()) {
            m_router.complete(requestId, false, QStringLiteral("Invalid package ID"));
            return;
        }
        const QString omnistoreBin = QStandardPaths::findExecutable(QStringLiteral("omnistore"));
        if (!omnistoreBin.isEmpty()) {
            const bool started = QProcess::startDetached(omnistoreBin, {QStringLiteral("install"), pkg});
            m_router.complete(requestId, started,
                started ? QStringLiteral("Opened OmniStore details for %1").arg(pkg)
                        : QStringLiteral("Failed to launch OmniStore"));
            return;
        }
        m_router.complete(requestId, false, QStringLiteral("OmniStore is unavailable"));
    };
    m_router.addCapability(std::move(storeDetails));

    Router::Capability sysMonitor;
    sysMonitor.id = QStringLiteral("org.meo.system.monitor.open");
    sysMonitor.title = QStringLiteral("Open System Monitor");
    sysMonitor.owner = QStringLiteral("org.meo.SystemMonitor");
    sysMonitor.effect = Router::Effect::Session;
    sysMonitor.dispatch = [this](const QString &requestId, const QVariantMap &) {
        const QString monitorBin = QStandardPaths::findExecutable(QStringLiteral("meo-system-monitor"));
        if (!monitorBin.isEmpty()) {
            const bool started = QProcess::startDetached(monitorBin, {});
            m_router.complete(requestId, started,
                started ? QStringLiteral("Opened System Monitor")
                        : QStringLiteral("Failed to launch System Monitor"));
            return;
        }
        launchDesktop(requestId, QStringLiteral("org.meo.SystemMonitor.desktop"));
    };
    m_router.addCapability(std::move(sysMonitor));

    Router::Capability openAi;
    openAi.id = QStringLiteral("org.meo.ai.open");
    openAi.title = QStringLiteral("Open Meo AI");
    openAi.owner = QStringLiteral("org.meo.MeoAI");
    openAi.effect = Router::Effect::Session;
    openAi.arguments = {{QStringLiteral("prompt"), QMetaType::QString}};
    openAi.dispatch = [this](const QString &requestId, const QVariantMap &arguments) {
        const QString prompt = arguments.value(QStringLiteral("prompt")).toString().trimmed();
        const QString aiBin = QStandardPaths::findExecutable(QStringLiteral("meo-ai-desktop"));
        if (!aiBin.isEmpty()) {
            QStringList args;
            if (!prompt.isEmpty()) {
                args << QStringLiteral("--prompt") << prompt;
            }
            const bool started = QProcess::startDetached(aiBin, args);
            m_router.complete(requestId, started,
                started ? QStringLiteral("Opened Meo AI") : QStringLiteral("Failed to launch Meo AI"));
            return;
        }
        QUrl url(QStringLiteral("meoai://ask"));
        if (!prompt.isEmpty()) {
            QUrlQuery query;
            query.addQueryItem(QStringLiteral("prompt"), prompt);
            url.setQuery(query);
        }
        const bool opened = QProcess::startDetached(QStringLiteral("xdg-open"), {url.toString()});
        m_router.complete(requestId, opened,
            opened ? QStringLiteral("Opened Meo AI") : QStringLiteral("Meo AI is unavailable"));
    };
    m_router.addCapability(std::move(openAi));

    Router::Capability volume;
    volume.id = QStringLiteral("org.meo.desktop.audio.setVolume");
    volume.title = QStringLiteral("Set volume");
    volume.effect = Router::Effect::Session;
    volume.arguments = {{QStringLiteral("percent"), QMetaType::Int}};
    volume.dispatch = [this](const QString &requestId, const QVariantMap &arguments) {
        const int percent = arguments.value(QStringLiteral("percent")).toInt();
        if (percent < 0 || percent > 100) {
            m_router.complete(requestId, false, QStringLiteral("Volume must be between 0 and 100"));
            return;
        }
        auto *sink = PulseAudioQt::Context::instance()->server()->defaultSink();
        if (!sink) {
            m_router.complete(requestId, false, QStringLiteral("Audio output is unavailable"));
            return;
        }
        sink->setVolume(qRound64(PulseAudioQt::normalVolume() * percent / 100.0));
        QPointer<PulseAudioQt::Sink> observed(sink);
        QTimer::singleShot(3000, this, [this, requestId, percent, observed] {
            if (!observed) {
                m_router.complete(requestId, false, QStringLiteral("Audio output disappeared"));
                return;
            }
            const int actual = qRound(100.0 * observed->volume() / PulseAudioQt::normalVolume());
            m_router.complete(requestId, qAbs(actual - percent) <= 1,
                qAbs(actual - percent) <= 1 ? QStringLiteral("Volume is %1%").arg(actual)
                    : QStringLiteral("Volume change could not be verified"));
        });
    };
    m_router.addCapability(std::move(volume));

    Router::Capability volumeStatus;
    volumeStatus.id = QStringLiteral("org.meo.desktop.audio.getVolume");
    volumeStatus.title = QStringLiteral("Read volume");
    volumeStatus.effect = Router::Effect::Read;
    volumeStatus.dispatch = [this](const QString &requestId, const QVariantMap &) {
        auto *sink = PulseAudioQt::Context::instance()->server()->defaultSink();
        if (!sink) {
            m_router.complete(requestId, false, QStringLiteral("Audio output is unavailable"));
            return;
        }
        const int percent = qRound(100.0 * sink->volume() / PulseAudioQt::normalVolume());
        m_router.complete(requestId, true, QStringLiteral("Volume is %1%").arg(percent));
    };
    m_router.addCapability(std::move(volumeStatus));

    // Live installer: propose-only and read-only. These never change the
    // system; the Installer treats a proposal as untrusted and the person
    // applies it there. Registered only in the MeoArch Live environment.
    if (InstallerCapabilities::liveEnvironment()) {
        Router::Capability proposal;
        proposal.id = QStringLiteral("org.meo.installer.proposal.submit");
        proposal.title = QStringLiteral("Suggest installer settings");
        proposal.owner = QStringLiteral("org.meo.installer");
        proposal.impact = QStringLiteral("Nothing changes until the person reviews and applies it in the Installer.");
        proposal.effect = Router::Effect::Session;
        proposal.arguments = {{QStringLiteral("proposal"), QMetaType::QString}};
        proposal.dispatch = [this](const QString &requestId, const QVariantMap &arguments) {
            QString message;
            const bool ok = InstallerCapabilities::submitProposal(
                arguments.value(QStringLiteral("proposal")).toString(), &message);
            m_router.complete(requestId, ok, message);
        };
        m_router.addCapability(std::move(proposal));

        Router::Capability log;
        log.id = QStringLiteral("org.meo.installer.log.read");
        log.title = QStringLiteral("Read installer log");
        log.owner = QStringLiteral("org.meo.installer");
        log.effect = Router::Effect::Read;
        log.arguments = {{QStringLiteral("lines"), QMetaType::Int}};
        log.dispatch = [this](const QString &requestId, const QVariantMap &arguments) {
            QString message;
            const bool ok = InstallerCapabilities::readLog(arguments.value(QStringLiteral("lines")).toInt(), &message);
            m_router.complete(requestId, ok, message);
        };
        m_router.addCapability(std::move(log));

        Router::Capability disks;
        disks.id = QStringLiteral("org.meo.installer.disks.list");
        disks.title = QStringLiteral("List storage devices");
        disks.owner = QStringLiteral("org.meo.installer");
        disks.effect = Router::Effect::Read;
        disks.dispatch = [this](const QString &requestId, const QVariantMap &) {
            QString message;
            const bool ok = InstallerCapabilities::listDisks(&message);
            m_router.complete(requestId, ok, message);
        };
        m_router.addCapability(std::move(disks));
    }
}

void RouterService::launchDesktop(const QString &requestId, const QString &desktopId)
{
    static const QRegularExpression validId(QStringLiteral("^[A-Za-z0-9_.-]+\\.desktop$"));
    if (!validId.match(desktopId).hasMatch()) {
        m_router.complete(requestId, false, QStringLiteral("Invalid desktop ID"));
        return;
    }
    const KService::Ptr service = KService::serviceByStorageId(desktopId);
    if (!service || !service->isApplication()) {
        m_router.complete(requestId, false, QStringLiteral("Application is unavailable"));
        return;
    }
    auto *job = new KIO::ApplicationLauncherJob(service, this);
    connect(job, &KJob::result, this, [this, requestId](KJob *finished) {
        m_router.complete(requestId, finished->error() == 0, finished->errorText());
    });
    job->start();
    QTimer::singleShot(30000, this, [this, requestId] {
        m_router.complete(requestId, false, QStringLiteral("Application activation timed out"));
    });
}

QVariantMap RouterService::intentView(const IntentRequest &request) const
{
    return {{QStringLiteral("requestId"), request.id},
            {QStringLiteral("state"), request.state},
            {QStringLiteral("message"), request.message},
            {QStringLiteral("actionRequestId"), request.actionRequestId}};
}

QVariantMap RouterService::SubmitText(const QString &text)
{
    if (text.trimmed().isEmpty() || text.size() > 4000)
        return {{QStringLiteral("state"), QStringLiteral("rejected")},
                {QStringLiteral("message"), QStringLiteral("Invalid request text")}};

    static const QRegularExpression volumePattern(
        QStringLiteral("^(?:音量\\s*调到\\s*|set\\s+volume\\s+to\\s+)(\\d{1,3})\\s*%?$"),
        QRegularExpression::CaseInsensitiveOption);
    const auto volumeMatch = volumePattern.match(text.trimmed());
    if (volumeMatch.hasMatch())
        return m_router.submit(QStringLiteral("org.meo.desktop.audio.setVolume"),
            {{QStringLiteral("percent"), volumeMatch.captured(1).toInt()}},
            calledFromDBus() ? message().service() : QString());
    if (QStringList{QStringLiteral("当前音量"), QStringLiteral("音量是多少"),
                    QStringLiteral("what is the volume")}.contains(text.trimmed().toLower()))
        return m_router.submit(QStringLiteral("org.meo.desktop.audio.getVolume"), {},
            calledFromDBus() ? message().service() : QString());
    static const QHash<QString, QString> localSettings{
        {QStringLiteral("打开蓝牙设置"), QStringLiteral("bluetooth")},
        {QStringLiteral("打开无线网络设置"), QStringLiteral("wifi")},
        {QStringLiteral("打开声音设置"), QStringLiteral("sound")},
        {QStringLiteral("打开通知设置"), QStringLiteral("notifications")},
        {QStringLiteral("打开显示设置"), QStringLiteral("display")},
        {QStringLiteral("打开电源设置"), QStringLiteral("power")},
        {QStringLiteral("打开外观设置"), QStringLiteral("appearance")},
        {QStringLiteral("打开账户设置"), QStringLiteral("accounts")},
        {QStringLiteral("打开存储设置"), QStringLiteral("storage")},
        {QStringLiteral("打开更新设置"), QStringLiteral("updates")},
        {QStringLiteral("打开应用设置"), QStringLiteral("applications")},
        {QStringLiteral("打开隐私设置"), QStringLiteral("privacy")},
    };
    const QString localPage = localSettings.value(text.trimmed());
    if (!localPage.isEmpty())
        return m_router.submit(QStringLiteral("org.meo.settings.openPage"),
            {{QStringLiteral("page"), localPage}},
            calledFromDBus() ? message().service() : QString());

    // Exact installed-app matches are resolved locally, including offline.
    // An ambiguous label is sent to the Account broker instead of guessing.
    static const QRegularExpression openPattern(QStringLiteral("^(?:打开\\s*|open\\s+)(.+)$"),
                                                QRegularExpression::CaseInsensitiveOption);
    const auto openMatch = openPattern.match(text.trimmed());
    if (openMatch.hasMatch()) {
        const QString label = openMatch.captured(1).trimmed();
        QString desktopId;
        for (const KService::Ptr &application : KService::allServices()) {
            if (!application || !application->isApplication() || application->noDisplay())
                continue;
            const bool matches = application->name().compare(label, Qt::CaseInsensitive) == 0
                || application->desktopEntryName().compare(label, Qt::CaseInsensitive) == 0;
            if (!matches)
                continue;
            if (!desktopId.isEmpty() && desktopId != application->storageId()) {
                desktopId.clear();
                break;
            }
            desktopId = application->storageId();
        }
        if (!desktopId.isEmpty())
            return m_router.submit(QStringLiteral("org.meo.application.launch"),
                {{QStringLiteral("desktopId"), desktopId}},
                calledFromDBus() ? message().service() : QString());
    }

    QDBusInterface account(QStringLiteral("org.meo.Accounts1"), QStringLiteral("/org/meo/Accounts1"),
                           QStringLiteral("org.meo.Accounts1"), QDBusConnection::sessionBus());
    const QDBusReply<QVariantList> connections = account.call(
        QStringLiteral("ListAvailableLocalAiConnections"), QStringLiteral("org.meo.AIRouter"));
    if (!connections.isValid())
        return {{QStringLiteral("state"), QStringLiteral("failed")},
                {QStringLiteral("message"), QStringLiteral("Meo Account AI broker is unavailable")}};
    QVariantMap selected;
    for (const QVariant &candidate : connections.value()) {
        const QVariantMap connection = candidate.toMap();
        if (!connection.value(QStringLiteral("automaticInference")).toMap()
                 .value(QStringLiteral("enabled")).toBool()
            || connection.value(QStringLiteral("defaultModel")).toString().isEmpty())
            continue;
        if (selected.isEmpty() || connection.value(QStringLiteral("provider")).toString() == QLatin1String("ollama"))
            selected = connection;
        if (selected.value(QStringLiteral("provider")).toString() == QLatin1String("ollama"))
            break;
    }
    if (selected.isEmpty())
        return {{QStringLiteral("state"), QStringLiteral("handoff")},
                {QStringLiteral("message"), QStringLiteral("Enable prompt-free system AI for a connection in Meo Settings")}};

    const QVariantMap arguments{
        {QStringLiteral("connectionId"), selected.value(QStringLiteral("id"))},
        {QStringLiteral("model"), selected.value(QStringLiteral("defaultModel"))},
        {QStringLiteral("purpose"), QStringLiteral("system_ai_routing")},
        {QStringLiteral("dataCategories"), QStringList{QStringLiteral("user_prompt")}},
        {QStringLiteral("systemPrompt"), QStringLiteral("Choose one registered action. Return only JSON with capabilityId and arguments. Allowed: org.meo.application.launch with desktopId string; org.meo.settings.openPage with page one of bluetooth,wifi,sound,notifications,display,power; org.meo.desktop.audio.setVolume with percent integer 0..100; org.meo.desktop.audio.getVolume with empty arguments. If none fits, return {}. Never invent a capability or command.")},
        {QStringLiteral("userPrompt"), text},
        {QStringLiteral("temperature"), 0.0},
        {QStringLiteral("maxOutputTokens"), 256},
    };
    const QDBusReply<QString> started = account.call(QStringLiteral("StartLocalAiOperation"),
        QStringLiteral("org.meo.AIRouter"), QStringLiteral("invoke"), arguments);
    if (!started.isValid() || started.value().isEmpty())
        return {{QStringLiteral("state"), QStringLiteral("failed")},
                {QStringLiteral("message"), QStringLiteral("Meo Account rejected the AI request")}};

    IntentRequest request;
    request.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    request.caller = calledFromDBus() ? message().service() : QString();
    request.accountRequestId = started.value();
    request.state = QStringLiteral("resolving");
    request.created = QDateTime::currentDateTimeUtc();
    m_intents.insert(request.id, request);
    m_intentByAccountRequest.insert(request.accountRequestId, request.id);
    emit RequestStateChanged(intentView(request));
    const QDBusReply<QVariantMap> current = account.call(QStringLiteral("GetRequest"), started.value());
    if (current.isValid())
        handleAccountResult(started.value(), current.value());
    return intentView(m_intents.value(request.id));
}

void RouterService::handleAccountResult(const QString &accountRequestId, const QVariantMap &result)
{
    const QString intentId = m_intentByAccountRequest.value(accountRequestId);
    auto it = m_intents.find(intentId);
    if (it == m_intents.end() || it->state != QLatin1String("resolving"))
        return;
    const QString state = result.value(QStringLiteral("state")).toString();
    if (state != QLatin1String("completed") && state != QLatin1String("failed")
        && state != QLatin1String("denied") && state != QLatin1String("expired"))
        return;
    if (state != QLatin1String("completed")) {
        it->state = QStringLiteral("failed");
        it->message = result.value(QStringLiteral("error")).toString();
    } else {
        QDBusInterface account(QStringLiteral("org.meo.Accounts1"),
                               QStringLiteral("/org/meo/Accounts1"),
                               QStringLiteral("org.meo.Accounts1"), QDBusConnection::sessionBus());
        const QDBusReply<QVariantMap> privateResult = account.call(
            QStringLiteral("GetRequest"), accountRequestId);
        if (!privateResult.isValid()
            || privateResult.value().value(QStringLiteral("state")).toString()
                   != QLatin1String("completed")) {
            it->state = QStringLiteral("failed");
            it->message = QStringLiteral("Meo Account AI result is unavailable");
            m_intentByAccountRequest.remove(accountRequestId);
            emit RequestStateChanged(intentView(*it));
            return;
        }
        const QByteArray response = privateResult.value()
                                        .value(QStringLiteral("text")).toString().toUtf8();
        QJsonParseError error;
        const QJsonObject intent = QJsonDocument::fromJson(response, &error).object();
        if (error.error != QJsonParseError::NoError || intent.size() != 2
            || !intent.value(QStringLiteral("capabilityId")).isString()
            || !intent.value(QStringLiteral("arguments")).isObject()) {
            it->state = QStringLiteral("rejected");
            it->message = QStringLiteral("AI returned no valid registered action");
        } else {
            const QString capabilityId = intent.value(QStringLiteral("capabilityId")).toString();
            QVariantMap typedArguments = intent.value(QStringLiteral("arguments")).toObject().toVariantMap();
            if (capabilityId == QLatin1String("org.meo.desktop.audio.setVolume")) {
                const QJsonValue percent = intent.value(QStringLiteral("arguments"))
                                               .toObject().value(QStringLiteral("percent"));
                if (percent.isDouble() && percent.toDouble() == percent.toInt())
                    typedArguments.insert(QStringLiteral("percent"), percent.toInt());
            }
            const QVariantMap action = m_router.submit(capabilityId, typedArguments, it->caller);
            const QString actionState = action.value(QStringLiteral("state")).toString();
            it->state = actionState == QLatin1String("rejected") || actionState == QLatin1String("failed")
                ? actionState : QStringLiteral("action_started");
            it->message = action.value(QStringLiteral("message")).toString();
            it->actionRequestId = action.value(QStringLiteral("requestId")).toString();
        }
    }
    m_intentByAccountRequest.remove(accountRequestId);
    emit RequestStateChanged(intentView(it.value()));
}

QVariantMap RouterService::SubmitRequest(const QString &capabilityId, const QVariantMap &arguments)
{
    return m_router.submit(capabilityId, arguments, calledFromDBus() ? message().service() : QString());
}

QVariantMap RouterService::DecideRequest(const QString &requestId, const QString &fingerprint, bool approve)
{
    return m_router.decide(requestId, fingerprint, approve, calledFromDBus() ? message().service() : QString());
}

QVariantMap RouterService::GetRequest(const QString &requestId)
{
    const QString caller = calledFromDBus() ? message().service() : QString();
    const auto intent = m_intents.constFind(requestId);
    if (intent != m_intents.cend())
        return intent->caller == caller ? intentView(intent.value())
            : QVariantMap{{QStringLiteral("state"), QStringLiteral("rejected")}};
    return m_router.get(requestId, caller);
}

QVariantList RouterService::ListCapabilities() const
{
    return m_router.capabilities();
}
