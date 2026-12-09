#include "systemmonitorwindow.h"

#include <KWindowSystem>

#include <QApplication>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QPixmap>
#include <QTimer>

namespace {

const QString kService = QStringLiteral("org.meo.SystemMonitor");
const QString kPath = QStringLiteral("/org/meo/SystemMonitor");
const QString kInterface = QStringLiteral("org.meo.SystemMonitor");

class Activator : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.meo.SystemMonitor")

public:
    explicit Activator(SystemMonitorWindow *window, QObject *parent = nullptr)
        : QObject(parent)
        , m_window(window)
    {
    }

public Q_SLOTS:
    void activate(const QString &activationToken, const QString &page)
    {
        if (!m_window)
            return;
        if (!activationToken.isEmpty())
            KWindowSystem::setCurrentXdgActivationToken(activationToken);
        if (!page.isEmpty())
            m_window->switchToPage(page);
        if (!m_window->isVisible() || m_window->isMinimized())
            m_window->showNormal();
        m_window->raise();
        if (m_window->windowHandle())
            KWindowSystem::activateWindow(m_window->windowHandle());
    }

private:
    SystemMonitorWindow *m_window;
};

} // namespace

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("meo-system-monitor"));
    app.setApplicationDisplayName(QStringLiteral("System Monitor"));
    app.setOrganizationName(QStringLiteral("Meo"));
    app.setDesktopFileName(QStringLiteral("org.meo.systemmonitor"));

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption pageOption(QStringLiteral("page"),
                                  QStringLiteral("Initial page: health, processes, performance, startup, services, users, or details"),
                                  QStringLiteral("page"),
                                  QStringLiteral("health"));
    parser.addOption(pageOption);
    QCommandLineOption shotOption(QStringLiteral("screenshot-dir"),
                                  QStringLiteral("Save processes and performance screenshots to directory and exit"),
                                  QStringLiteral("dir"));
    parser.addOption(shotOption);
    parser.process(app);
    const QString initialPage = parser.value(pageOption);
    const QString screenshotDir = parser.value(shotOption);

    QDBusConnection bus = QDBusConnection::sessionBus();
    const bool primary = !bus.isConnected() || bus.registerService(kService);
    if (!primary) {
        QDBusMessage message = QDBusMessage::createMethodCall(
            kService, kPath, kInterface, QStringLiteral("activate"));
        message << qEnvironmentVariable("XDG_ACTIVATION_TOKEN") << initialPage;
        const QDBusMessage reply = bus.call(message, QDBus::Block, 3000);
        if (reply.type() != QDBusMessage::ErrorMessage)
            return 0;
    }

    SystemMonitorWindow window(initialPage);
    Activator activator(&window);
    if (primary && bus.isConnected() && screenshotDir.isEmpty())
        bus.registerObject(kPath, &activator, QDBusConnection::ExportAllSlots);

    window.show();
    if (!screenshotDir.isEmpty()) {
        QDir().mkpath(screenshotDir);
        window.switchToPage(QStringLiteral("health"));
        QTimer::singleShot(1600, &window, [&window, screenshotDir] {
            window.grab().save(QDir(screenshotDir).filePath(QStringLiteral("health.png")));
            window.switchToPage(QStringLiteral("services"));
            QTimer::singleShot(1800, &window, [&window, screenshotDir] {
                window.grab().save(QDir(screenshotDir).filePath(QStringLiteral("services.png")));
                window.switchToPage(QStringLiteral("processes"));
                QTimer::singleShot(1600, &window, [&window, screenshotDir] {
                    window.grab().save(QDir(screenshotDir).filePath(QStringLiteral("processes.png")));
                    window.switchToPage(QStringLiteral("performance"));
                    QTimer::singleShot(2200, &window, [&window, screenshotDir] {
                        window.grab().save(QDir(screenshotDir).filePath(QStringLiteral("performance.png")));
                        QApplication::quit();
                    });
                });
            });
        });
    }
    return app.exec();
}

#include "systemmonitor-main.moc"
