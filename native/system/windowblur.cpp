#include "windowblur.h"

#include <KWindowEffects>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QPainterPath>
#include <QPolygonF>
#include <QTimer>
#include <QVariantMap>

WindowBlur::WindowBlur(QObject *parent)
    : QObject(parent)
{
}

WindowBlur::~WindowBlur()
{
    if (m_window) {
        m_window->removeEventFilter(this);
    }
    withdraw();
}

QRegion WindowBlur::roundedRegion(const QRectF &rect, qreal radius)
{
    if (rect.isEmpty() || rect.width() < 2.0 || rect.height() < 2.0) {
        return {};
    }
    const qreal r = qBound<qreal>(0, radius, qMin(rect.width(), rect.height()) / 2);
    QPainterPath path;
    path.addRoundedRect(rect, r, r);
    return QRegion(path.toFillPolygon().toPolygon());
}

void WindowBlur::setWindow(QWindow *window)
{
    if (m_window == window) {
        return;
    }
    withdraw();
    if (m_window) {
        m_window->removeEventFilter(this);
        disconnect(m_window, nullptr, this, nullptr);
    }
    m_window = window;
    if (m_window) {
        m_window->installEventFilter(this);
        connect(m_window, &QWindow::visibleChanged, this, [this]() { scheduleApply(); });
        connect(m_window, &QWindow::widthChanged, this, [this]() { scheduleApply(); });
        connect(m_window, &QWindow::heightChanged, this, [this]() { scheduleApply(); });
    }
    Q_EMIT windowChanged();
    scheduleApply();
}

void WindowBlur::setEnabled(bool enabled)
{
    if (m_enabled == enabled) {
        return;
    }
    m_enabled = enabled;
    Q_EMIT enabledChanged();
    scheduleApply();
}

void WindowBlur::setRect(const QRectF &rect)
{
    if (m_rect == rect) {
        return;
    }
    m_rect = rect;
    Q_EMIT rectChanged();
    scheduleApply();
}

void WindowBlur::setRadius(qreal radius)
{
    if (qFuzzyCompare(m_radius, radius)) {
        return;
    }
    m_radius = radius;
    Q_EMIT radiusChanged();
    scheduleApply();
}

void WindowBlur::setRects(const QVariantList &rects)
{
    if (m_rects == rects) {
        return;
    }
    m_rects = rects;
    Q_EMIT rectsChanged();
    scheduleApply();
}

bool WindowBlur::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_window) {
        switch (event->type()) {
        case QEvent::Expose:
        case QEvent::Show:
        case QEvent::Resize:
        case QEvent::PlatformSurface:
            scheduleApply();
            break;
        default:
            break;
        }
    }
    return QObject::eventFilter(watched, event);
}

void WindowBlur::scheduleApply()
{
    apply();
    if (!m_applyScheduled && m_window) {
        m_applyScheduled = true;
        QTimer::singleShot(0, this, [this]() {
            m_applyScheduled = false;
            apply();
        });
    }
}

QRegion WindowBlur::buildRegion() const
{
    if (!m_rects.isEmpty()) {
        QRegion combined;
        for (const QVariant &entry : m_rects) {
            const QVariantMap map = entry.toMap();
            const QRectF r(map.value(QStringLiteral("x")).toReal(),
                           map.value(QStringLiteral("y")).toReal(),
                           map.value(QStringLiteral("width")).toReal(),
                           map.value(QStringLiteral("height")).toReal());
            const qreal rad = map.contains(QStringLiteral("radius"))
                                  ? map.value(QStringLiteral("radius")).toReal()
                                  : m_radius;
            combined |= roundedRegion(r, rad);
        }
        return combined;
    }
    return roundedRegion(m_rect, m_radius);
}

void WindowBlur::withdraw()
{
    if (m_applied && m_window) {
        KWindowEffects::enableBlurBehind(m_window, false);
        KWindowEffects::enableBackgroundContrast(m_window, false);
    }
    m_applied = false;
}

namespace {

void ensureKWinBlurLoadedOnce()
{
    static bool requested = false;
    if (requested) {
        return;
    }
    requested = true;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return;
    }
    for (const QString &effect : {QStringLiteral("blur"), QStringLiteral("contrast")}) {
        QDBusMessage msg = QDBusMessage::createMethodCall(
            QStringLiteral("org.kde.KWin"),
            QStringLiteral("/Effects"),
            QStringLiteral("org.kde.kwin.Effects"),
            QStringLiteral("loadEffect"));
        msg << effect;
        bus.asyncCall(msg);
    }
}

} // namespace

void WindowBlur::apply()
{
    if (!m_window || !m_enabled || !m_window->isVisible()) {
        withdraw();
        return;
    }
    const QRegion region = buildRegion();
    if (region.isEmpty()) {
        withdraw();
        return;
    }
    ensureKWinBlurLoadedOnce();
    KWindowEffects::enableBlurBehind(m_window, true, region);
    KWindowEffects::enableBackgroundContrast(m_window, true, 1.06, 1.08, 1.12, region);
    m_applied = true;
}
