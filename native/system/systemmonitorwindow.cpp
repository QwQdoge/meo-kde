#include "systemmonitorwindow.h"
#include "diagnostics/diagnosticscontroller.h"
#include "dynamiccolors.h"
#include "performancecontroller.h"
#include "taskmanagercontroller.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDesktopServices>
#include <QEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTableView>
#include <QTextEdit>
#include <QUrl>
#include <QUrlQuery>
#include <QVariantAnimation>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {

QString formatBytes(double bytes)
{
    if (!std::isfinite(bytes) || bytes < 0.0)
        return QStringLiteral("—");
    static const char *units[] = {"B", "KiB", "MiB", "GiB", "TiB"};
    double scaled = bytes;
    int unit = 0;
    while (scaled >= 1024.0 && unit < 4) {
        scaled /= 1024.0;
        ++unit;
    }
    const int digits = unit >= 3 ? 1 : (unit == 0 ? 0 : 1);
    return QString::number(scaled, 'f', digits) + QLatin1Char(' ') + QLatin1String(units[unit]);
}

QString formatRate(double bytesPerSec)
{
    if (!std::isfinite(bytesPerSec) || bytesPerSec < 0.0)
        return QStringLiteral("—");
    if (bytesPerSec < 1024.0)
        return QString::number(std::round(bytesPerSec), 'f', 0) + QStringLiteral(" B/s");
    return formatBytes(bytesPerSec) + QStringLiteral("/s");
}

QString formatBits(double bytesPerSec)
{
    const double bits = std::max(0.0, bytesPerSec) * 8.0;
    if (bits >= 1e9) return QString::number(bits / 1e9, 'f', 1) + QStringLiteral(" Gbps");
    if (bits >= 1e6) return QString::number(bits / 1e6, 'f', 1) + QStringLiteral(" Mbps");
    if (bits >= 1e3) return QString::number(std::round(bits / 1e3), 'f', 0) + QStringLiteral(" Kbps");
    return QString::number(std::round(bits), 'f', 0) + QStringLiteral(" bps");
}

QString formatUptime(qint64 seconds)
{
    if (seconds < 0)
        return QStringLiteral("—");
    const qint64 days = seconds / 86400;
    const qint64 hours = (seconds % 86400) / 3600;
    const qint64 mins = (seconds % 3600) / 60;
    const qint64 secs = seconds % 60;
    const QString clock = QStringLiteral("%1:%2:%3")
                              .arg(hours, 2, 10, QLatin1Char('0'))
                              .arg(mins, 2, 10, QLatin1Char('0'))
                              .arg(secs, 2, 10, QLatin1Char('0'));
    return days > 0 ? QStringLiteral("%1 d %2").arg(days).arg(clock) : clock;
}

QString stateLabel(const QString &state)
{
    if (state == QLatin1String("R")) return QObject::tr("Running");
    if (state == QLatin1String("S")) return QObject::tr("Sleeping");
    if (state == QLatin1String("D")) return QObject::tr("Waiting");
    if (state == QLatin1String("T") || state == QLatin1String("t")) return QObject::tr("Stopped");
    if (state == QLatin1String("Z")) return QObject::tr("Zombie");
    if (state == QLatin1String("I")) return QObject::tr("Idle");
    return state.isEmpty() ? QStringLiteral("—") : state;
}

QString categoryLabel(const QString &cat)
{
    if (cat == QLatin1String("app")) return QObject::tr("App");
    if (cat == QLatin1String("system")) return QObject::tr("System");
    return QObject::tr("Background");
}

QVector<double> toDoubleVector(const QVariantList &list)
{
    QVector<double> out;
    out.reserve(list.size());
    for (const QVariant &v : list)
        out.append(v.toDouble());
    return out;
}

QColor parseKdeColor(const KConfigGroup &group, const char *key, const QColor &fallback)
{
    const QString raw = group.readEntry(key, QString());
    const QStringList parts = raw.split(QLatin1Char(','));
    if (parts.size() >= 3) {
        bool okR = false, okG = false, okB = false;
        const int r = parts[0].trimmed().toInt(&okR);
        const int g = parts[1].trimmed().toInt(&okG);
        const int b = parts[2].trimmed().toInt(&okB);
        if (okR && okG && okB)
            return QColor(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255));
    }
    const QColor direct(raw);
    return direct.isValid() ? direct : fallback;
}

QColor schemeColor(const QVariantMap &scheme, const char *key, const QColor &fallback)
{
    const QVariant val = scheme.value(QLatin1String(key));
    if (val.canConvert<QColor>()) {
        const QColor c = val.value<QColor>();
        if (c.isValid())
            return c;
    }
    const QColor parsed(val.toString());
    return parsed.isValid() ? parsed : fallback;
}

PixelPalette buildPixelPalette()
{
    PixelPalette p;
    p.dark = QApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;

    // Read Meo dynamic color seed (falling back to AccentColor or Material Violet)
    // and derive the full Material 3 HCT scheme with safe defaults.
    auto cfg = KSharedConfig::openConfig(QStringLiteral("kdeglobals"));
    cfg->reparseConfiguration();
    const KConfigGroup general(cfg, QStringLiteral("General"));
    const KConfigGroup win(cfg, QStringLiteral("Colors:Window"));

    if (!p.dark) {
        const QColor winBg = parseKdeColor(win, "BackgroundNormal", QColor());
        if (winBg.isValid() && winBg.lightnessF() < 0.45)
            p.dark = true;
    }

    QColor seed = parseKdeColor(general, "MeoDynamicColorSeed", QColor());
    if (!seed.isValid())
        seed = parseKdeColor(general, "AccentColor", QColor());
    if (!seed.isValid())
        seed = QColor(0x67, 0x50, 0xa4);

    const QVariantMap scheme = DynamicColors::qmlSchemeFor(seed, p.dark);

    p.bg                 = schemeColor(scheme, "surfaceContainerLow",  p.dark ? QColor(QStringLiteral("#111318")) : QColor(QStringLiteral("#f7f9fc")));
    p.surface            = schemeColor(scheme, "surface",              p.dark ? QColor(QStringLiteral("#1a1c22")) : QColor(QStringLiteral("#ffffff")));
    p.surfaceLow         = schemeColor(scheme, "surfaceContainerLow",  p.bg);
    p.surfaceHigh        = schemeColor(scheme, "surfaceContainer",     p.dark ? QColor(QStringLiteral("#22242c")) : QColor(QStringLiteral("#eef2f7")));
    p.surfaceHighest     = schemeColor(scheme, "surfaceContainerHigh", p.dark ? QColor(QStringLiteral("#2a2d37")) : QColor(QStringLiteral("#e5eaf2")));
    p.text               = schemeColor(scheme, "contentOnSurface",     p.dark ? QColor(QStringLiteral("#e3e2e6")) : QColor(QStringLiteral("#1a1c1e")));
    p.muted              = schemeColor(scheme, "contentOnSurfaceVariant", p.dark ? QColor(QStringLiteral("#9ea3ae")) : QColor(QStringLiteral("#5c6370")));
    p.primary            = schemeColor(scheme, "primary",              p.dark ? QColor(QStringLiteral("#a8c7fa")) : QColor(QStringLiteral("#0b57d0")));
    p.onPrimary          = schemeColor(scheme, "contentOnPrimary",     p.dark ? QColor(QStringLiteral("#062e6f")) : QColor(QStringLiteral("#ffffff")));
    p.primaryContainer   = schemeColor(scheme, "primaryContainer",     p.dark ? QColor(QStringLiteral("#284777")) : QColor(QStringLiteral("#d3e3fd")));
    p.onPrimaryContainer = schemeColor(scheme, "contentOnPrimaryContainer", p.dark ? QColor(QStringLiteral("#d3e3fd")) : QColor(QStringLiteral("#041e49")));
    p.secondary          = schemeColor(scheme, "secondary",            p.dark ? QColor(QStringLiteral("#bec6dc")) : QColor(QStringLiteral("#565e71")));
    p.secondaryContainer = schemeColor(scheme, "secondaryContainer",   p.dark ? QColor(QStringLiteral("#3e4759")) : QColor(QStringLiteral("#dae2f9")));
    p.tertiary           = schemeColor(scheme, "tertiary",             p.dark ? QColor(QStringLiteral("#ddbce0")) : QColor(QStringLiteral("#705575")));
    p.outline            = schemeColor(scheme, "outline",              p.dark ? QColor(QStringLiteral("#44474e")) : QColor(QStringLiteral("#74777f")));
    p.outlineVariant     = schemeColor(scheme, "outlineVariant",       p.dark ? QColor(QStringLiteral("#2e323c")) : QColor(QStringLiteral("#dde3ea")));
    p.danger             = schemeColor(scheme, "error",                p.dark ? QColor(QStringLiteral("#f2b8b5")) : QColor(QStringLiteral("#b3261e")));
    p.dangerContainer    = schemeColor(scheme, "errorContainer",       p.dark ? QColor(QStringLiteral("#8c1d18")) : QColor(QStringLiteral("#f9dedc")));
    return p;
}

} // namespace

// ── PixelNavBar ─────────────────────────────────────────────────────────────

PixelNavBar::PixelNavBar(QWidget *parent)
    : QWidget(parent)
    , m_anim(new QVariantAnimation(this))
{
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    m_anim->setDuration(200);
    m_anim->setEasingCurve(QEasingCurve::OutCubic);
    m_anim->setStartValue(0.0);
    m_anim->setEndValue(1.0);
    connect(m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        const qreal t = v.toReal();
        m_indicatorRect = QRectF(
            m_animStartRect.x() + (m_animEndRect.x() - m_animStartRect.x()) * t,
            m_animStartRect.y() + (m_animEndRect.y() - m_animStartRect.y()) * t,
            m_animStartRect.width() + (m_animEndRect.width() - m_animStartRect.width()) * t,
            m_animStartRect.height() + (m_animEndRect.height() - m_animStartRect.height()) * t);
        update();
    });
}

void PixelNavBar::setTabs(const QList<Tab> &tabs)
{
    m_tabs = tabs;
    updateGeometry();
    setCurrentIndex(0, false);
}

void PixelNavBar::setPalette(const PixelPalette &palette)
{
    m_palette = palette;
    update();
}

QSize PixelNavBar::sizeHint() const
{
    QFont f = font();
    f.setPointSizeF(9.5);
    f.setWeight(QFont::DemiBold);
    const QFontMetrics fm(f);
    int total = 12;
    for (const Tab &tab : m_tabs)
        total += fm.horizontalAdvance(tab.label) + 28;
    return QSize(std::max(380, total), 40);
}

QRectF PixelNavBar::tabRect(int index) const
{
    if (m_tabs.isEmpty() || index < 0 || index >= m_tabs.size())
        return {};
    QFont f = font();
    f.setPointSizeF(9.5);
    f.setWeight(QFont::DemiBold);
    const QFontMetrics fm(f);

    const qreal pad = 4.0;
    const qreal availW = std::max<qreal>(1.0, width() - pad * 2.0);
    QVector<qreal> weights;
    weights.reserve(m_tabs.size());
    qreal totalWeight = 0.0;
    for (const Tab &tab : m_tabs) {
        const qreal w = fm.horizontalAdvance(tab.label) + 24.0;
        weights.append(w);
        totalWeight += w;
    }

    qreal x = pad;
    for (int i = 0; i < m_tabs.size(); ++i) {
        const qreal w = availW * (weights[i] / totalWeight);
        if (i == index)
            return QRectF(x, pad, w, height() - pad * 2.0);
        x += w;
    }
    return {};
}

void PixelNavBar::setCurrentIndex(int index, bool animate)
{
    if (index < 0 || index >= m_tabs.size())
        return;
    m_currentIndex = index;
    const QRectF target = tabRect(index);
    if (animate && isVisible() && m_indicatorRect.width() > 0 && target.width() > 0) {
        m_animStartRect = m_indicatorRect;
        m_animEndRect = target;
        m_anim->stop();
        m_anim->start();
    } else {
        m_anim->stop();
        m_indicatorRect = target;
        m_animEndRect = target;
        update();
    }
}

void PixelNavBar::resizeEvent(QResizeEvent *)
{
    m_anim->stop();
    m_indicatorRect = tabRect(m_currentIndex);
    m_animEndRect = m_indicatorRect;
}

void PixelNavBar::mousePressEvent(QMouseEvent *event)
{
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (tabRect(i).contains(event->position())) {
            if (i != m_currentIndex) {
                setCurrentIndex(i, true);
                Q_EMIT tabSelected(i);
            }
            return;
        }
    }
}

void PixelNavBar::mouseMoveEvent(QMouseEvent *event)
{
    int hovered = -1;
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (tabRect(i).contains(event->position())) {
            hovered = i;
            break;
        }
    }
    if (hovered != m_hoverIndex) {
        m_hoverIndex = hovered;
        update();
    }
}

void PixelNavBar::leaveEvent(QEvent *)
{
    if (m_hoverIndex != -1) {
        m_hoverIndex = -1;
        update();
    }
}

void PixelNavBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF bgRect = rect().adjusted(0, 0, -1, -1);
    p.setPen(Qt::NoPen);
    p.setBrush(m_palette.surfaceHigh);
    p.drawRoundedRect(bgRect, bgRect.height() / 2.0, bgRect.height() / 2.0);

    if (m_hoverIndex >= 0 && m_hoverIndex != m_currentIndex) {
        QRectF hr = tabRect(m_hoverIndex).adjusted(2, 2, -2, -2);
        QColor hoverCol = m_palette.text;
        hoverCol.setAlphaF(0.06);
        p.setPen(Qt::NoPen);
        p.setBrush(hoverCol);
        p.drawRoundedRect(hr, hr.height() / 2.0, hr.height() / 2.0);
    }

    if (m_indicatorRect.width() > 0) {
        QRectF pill = m_indicatorRect.adjusted(2.0, 2.0, -2.0, -2.0);
        p.setPen(Qt::NoPen);
        p.setBrush(m_palette.primaryContainer);
        p.drawRoundedRect(pill, pill.height() / 2.0, pill.height() / 2.0);
    }

    QFont f = font();
    f.setPointSizeF(9.5);
    for (int i = 0; i < m_tabs.size(); ++i) {
        const bool active = (i == m_currentIndex);
        f.setWeight(active ? QFont::DemiBold : QFont::Medium);
        p.setFont(f);
        p.setPen(active ? m_palette.onPrimaryContainer : m_palette.muted);
        p.drawText(tabRect(i), Qt::AlignCenter, m_tabs[i].label);
    }
}

// ── SparklineWidget ─────────────────────────────────────────────────────────

SparklineWidget::SparklineWidget(QWidget *parent)
    : QWidget(parent)
    , m_primaryColor(QColor(QStringLiteral("#0b57d0")))
    , m_secondaryColor(QColor(QStringLiteral("#6750a4")))
    , m_gridColor(QColor(128, 128, 128, 45))
{
    setMinimumHeight(56);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void SparklineWidget::setSeries(const QVector<double> &primary,
                                const QVector<double> &secondary,
                                double maximum)
{
    m_primary = primary;
    m_secondary = secondary;
    m_maximum = maximum;
    update();
}

void SparklineWidget::setColors(const QColor &primary, const QColor &secondary, const QColor &grid)
{
    m_primaryColor = primary;
    m_secondaryColor = secondary;
    m_gridColor = grid;
    update();
}

void SparklineWidget::setShowGrid(bool show)
{
    m_showGrid = show;
    update();
}

void SparklineWidget::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF r = rect().adjusted(2, 2, -2, -2);
    if (r.width() <= 4 || r.height() <= 4)
        return;

    if (m_showGrid) {
        painter.setPen(QPen(m_gridColor, 1.0));
        for (int c = 1; c < 10; ++c) {
            const qreal x = r.left() + r.width() * c / 10.0;
            painter.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
        }
        for (int row = 1; row < 4; ++row) {
            const qreal y = r.top() + r.height() * row / 4.0;
            painter.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
        }
        painter.drawRoundedRect(r, 12, 12);
    }

    double maxVal = m_maximum;
    if (maxVal <= 0.0) {
        maxVal = 1.0;
        for (double v : m_primary) maxVal = std::max(maxVal, v);
        for (double v : m_secondary) maxVal = std::max(maxVal, v);
    }

    auto drawSeries = [&](const QVector<double> &series, const QColor &color, bool fill) {
        if (series.size() < 2)
            return;
        QPainterPath linePath;
        const qreal denom = std::max<qsizetype>(1, series.size() - 1);
        for (qsizetype i = 0; i < series.size(); ++i) {
            const qreal x = r.left() + r.width() * (static_cast<qreal>(i) / denom);
            const qreal norm = std::clamp(series[i] / maxVal, 0.0, 1.0);
            const qreal y = r.bottom() - norm * (r.height() - 6.0);
            if (i == 0) {
                linePath.moveTo(x, y);
            } else {
                const qreal prevX = r.left() + r.width() * (static_cast<qreal>(i - 1) / denom);
                const qreal prevNorm = std::clamp(series[i - 1] / maxVal, 0.0, 1.0);
                const qreal prevY = r.bottom() - prevNorm * (r.height() - 6.0);
                const qreal midX = (prevX + x) * 0.5;
                linePath.cubicTo(midX, prevY, midX, y, x, y);
            }
        }
        if (fill) {
            QPainterPath fillPath = linePath;
            fillPath.lineTo(r.right(), r.bottom());
            fillPath.lineTo(r.left(), r.bottom());
            fillPath.closeSubpath();
            QLinearGradient grad(r.topLeft(), r.bottomLeft());
            QColor topCol = color;
            topCol.setAlphaF(0.24);
            QColor botCol = color;
            botCol.setAlphaF(0.02);
            grad.setColorAt(0.0, topCol);
            grad.setColorAt(1.0, botCol);
            painter.fillPath(fillPath, grad);
        }
        painter.setPen(QPen(color, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPath(linePath);
    };

    drawSeries(m_primary, m_primaryColor, true);
    drawSeries(m_secondary, m_secondaryColor, false);
}

// ── ResourceListDelegate ────────────────────────────────────────────────────

ResourceListDelegate::ResourceListDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
}

void ResourceListDelegate::setPalette(const PixelPalette &palette)
{
    m_palette = palette;
}

QSize ResourceListDelegate::sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const
{
    return QSize(220, 62);
}

void ResourceListDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    const bool selected = option.state & QStyle::State_Selected;
    const bool hovered = option.state & QStyle::State_MouseOver;
    const QRectF cardRect = QRectF(option.rect).adjusted(3, 3, -3, -3);

    painter->setPen(selected ? QPen(m_palette.primary, 1.5) : QPen(m_palette.outlineVariant, 1.0));
    painter->setBrush(selected ? m_palette.primaryContainer
                               : (hovered ? m_palette.surfaceHighest : m_palette.surface));
    painter->drawRoundedRect(cardRect, 14, 14);

    // Mini sparkline on the left
    const QRectF sparkRect(cardRect.left() + 10, cardRect.top() + 12, 54, cardRect.height() - 24);
    const QVariantList history = index.data(Qt::UserRole + 2).toList();
    const double maxVal = index.data(Qt::UserRole + 3).toDouble();
    const QColor accent = index.data(Qt::UserRole + 4).value<QColor>();

    painter->setPen(Qt::NoPen);
    QColor sparkBg = accent;
    sparkBg.setAlphaF(0.10);
    painter->setBrush(sparkBg);
    painter->drawRoundedRect(sparkRect, 8, 8);

    if (history.size() >= 2) {
        double effMax = maxVal > 0.0 ? maxVal : 1.0;
        if (maxVal <= 0.0) {
            for (const QVariant &v : history)
                effMax = std::max(effMax, v.toDouble());
        }
        QPainterPath path;
        const qreal denom = std::max<qsizetype>(1, history.size() - 1);
        for (qsizetype i = 0; i < history.size(); ++i) {
            const qreal x = sparkRect.left() + 3 + (sparkRect.width() - 6) * (static_cast<qreal>(i) / denom);
            const qreal norm = std::clamp(history[i].toDouble() / effMax, 0.0, 1.0);
            const qreal y = sparkRect.bottom() - 3 - norm * (sparkRect.height() - 6);
            if (i == 0) path.moveTo(x, y);
            else path.lineTo(x, y);
        }
        painter->setPen(QPen(accent, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(path);
    }

    const QRectF textRect(sparkRect.right() + 10, cardRect.top() + 8,
                          cardRect.right() - sparkRect.right() - 18, cardRect.height() - 16);
    const QString title = index.data(Qt::DisplayRole).toString();
    const QString sub = index.data(Qt::UserRole + 1).toString();

    QFont f = option.font;
    f.setWeight(QFont::DemiBold);
    f.setPointSizeF(9.5);
    painter->setFont(f);
    painter->setPen(selected ? m_palette.onPrimaryContainer : m_palette.text);
    painter->drawText(textRect.adjusted(0, 0, 0, -textRect.height() * 0.45),
                      Qt::AlignLeft | Qt::AlignVCenter, title);

    f.setWeight(QFont::Normal);
    f.setPointSizeF(8.5);
    painter->setFont(f);
    painter->setPen(selected ? m_palette.onPrimaryContainer : m_palette.muted);
    painter->drawText(textRect.adjusted(0, textRect.height() * 0.48, 0, 0),
                      Qt::AlignLeft | Qt::AlignVCenter, sub);

    painter->restore();
}

// ── CoreGridWidget ──────────────────────────────────────────────────────────

CoreGridWidget::CoreGridWidget(QWidget *parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void CoreGridWidget::setCores(const QVariantList &cores)
{
    m_cores = cores;
    updateGeometry();
    update();
}

void CoreGridWidget::setPalette(const PixelPalette &palette)
{
    m_palette = palette;
    update();
}

QSize CoreGridWidget::sizeHint() const
{
    const int cols = std::max(2, std::min(8, std::max(1, width()) / 120));
    const int rows = std::max(1, (static_cast<int>(m_cores.size()) + cols - 1) / cols);
    return QSize(400, rows * 58 + 8);
}

void CoreGridWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const int n = m_cores.size();
    if (n <= 0)
        return;

    const int cols = std::max(2, std::min(8, std::max(1, width()) / 120));
    const int rows = (n + cols - 1) / cols;
    const qreal gap = 8.0;
    const qreal cellW = (width() - gap * (cols - 1)) / cols;
    const qreal cellH = std::max(46.0, (height() - gap * (rows - 1)) / rows);

    QFont f = font();
    for (int i = 0; i < n; ++i) {
        const QVariantMap core = m_cores[i].toMap();
        const double usage = std::clamp(core.value(QStringLiteral("usage")).toDouble(), 0.0, 100.0);
        const int r = i / cols;
        const int c = i % cols;
        const QRectF cell(c * (cellW + gap), r * (cellH + gap), cellW, cellH);

        p.setPen(QPen(m_palette.outlineVariant, 1.0));
        p.setBrush(m_palette.surface);
        p.drawRoundedRect(cell, 12, 12);

        const QRectF barTrack(cell.left() + 10, cell.bottom() - 14, cell.width() - 20, 6);
        p.setPen(Qt::NoPen);
        p.setBrush(m_palette.surfaceHighest);
        p.drawRoundedRect(barTrack, 3, 3);

        const QRectF barFill(barTrack.left(), barTrack.top(),
                             barTrack.width() * (usage / 100.0), barTrack.height());
        p.setBrush(usage > 85.0 ? m_palette.danger : m_palette.primary);
        p.drawRoundedRect(barFill, 3, 3);

        f.setPointSizeF(8.5);
        f.setWeight(QFont::Medium);
        p.setFont(f);
        p.setPen(m_palette.muted);
        p.drawText(cell.adjusted(10, 6, -10, -18), Qt::AlignLeft | Qt::AlignTop,
                   QStringLiteral("CPU %1").arg(i));

        f.setPointSizeF(9.5);
        f.setWeight(QFont::DemiBold);
        p.setFont(f);
        p.setPen(m_palette.text);
        p.drawText(cell.adjusted(10, 6, -10, -18), Qt::AlignRight | Qt::AlignTop,
                   QStringLiteral("%1%").arg(std::round(usage)));
    }
}

// ── ProcessTableModel ───────────────────────────────────────────────────────

ProcessTableModel::ProcessTableModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

void ProcessTableModel::setProcesses(const QVariantList &processes, bool grouped, bool tree)
{
    beginResetModel();
    m_rows = processes;
    m_grouped = grouped;
    m_tree = tree;
    endResetModel();
}

QVariantMap ProcessTableModel::processAt(int row) const
{
    if (row < 0 || row >= m_rows.size())
        return {};
    return m_rows.at(row).toMap();
}

int ProcessTableModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

int ProcessTableModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColCount;
}

QVariant ProcessTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return {};

    const QVariantMap row = m_rows.at(index.row()).toMap();
    if (role == Qt::TextAlignmentRole) {
        if (index.column() == ColPid || index.column() == ColCpu || index.column() == ColMemory)
            return int(Qt::AlignRight | Qt::AlignVCenter);
        return int(Qt::AlignLeft | Qt::AlignVCenter);
    }

    if (role == Qt::UserRole) {
        switch (index.column()) {
        case ColName:     return row.value(QStringLiteral("appName")).toString().isEmpty()
                                 ? row.value(QStringLiteral("name")).toString()
                                 : row.value(QStringLiteral("appName")).toString();
        case ColPid:      return m_grouped ? row.value(QStringLiteral("processCount")).toLongLong()
                                           : row.value(QStringLiteral("pid")).toLongLong();
        case ColCategory: return row.value(QStringLiteral("category")).toString();
        case ColCpu:      return row.value(QStringLiteral("cpu")).toDouble();
        case ColMemory:   return row.value(QStringLiteral("memoryBytes")).toDouble();
        case ColDisk:     return row.value(QStringLiteral("diskReadBytesPerSecond")).toDouble()
                               + row.value(QStringLiteral("diskWriteBytesPerSecond")).toDouble();
        case ColUser:     return row.value(QStringLiteral("user")).toString();
        case ColState:    return row.value(QStringLiteral("state")).toString();
        default:          return {};
        }
    }

    if (role != Qt::DisplayRole)
        return {};

    switch (index.column()) {
    case ColName: {
        const QString appName = row.value(QStringLiteral("appName")).toString();
        QString label = appName.isEmpty() ? row.value(QStringLiteral("name")).toString() : appName;
        if (m_grouped) {
            const int cnt = row.value(QStringLiteral("processCount")).toInt();
            if (cnt > 1)
                label += tr("  (%1)").arg(cnt);
        } else if (m_tree) {
            const int depth = std::clamp(row.value(QStringLiteral("treeDepth")).toInt(), 0, 12);
            if (depth > 0)
                label = QString(depth * 2, QLatin1Char(' ')) + QStringLiteral("↳ ") + label;
        }
        return label;
    }
    case ColPid:
        return m_grouped ? row.value(QStringLiteral("processCount")).toLongLong()
                         : row.value(QStringLiteral("pid")).toLongLong();
    case ColCategory:
        return categoryLabel(row.value(QStringLiteral("category")).toString());
    case ColCpu:
        return QString::number(row.value(QStringLiteral("cpu")).toDouble(), 'f', 1) + QLatin1Char('%');
    case ColMemory:
        return formatBytes(row.value(QStringLiteral("memoryBytes")).toDouble());
    case ColDisk: {
        const double r = row.value(QStringLiteral("diskReadBytesPerSecond")).toDouble();
        const double w = row.value(QStringLiteral("diskWriteBytesPerSecond")).toDouble();
        if (r < 1.0 && w < 1.0)
            return QStringLiteral("0 B/s");
        return QStringLiteral("R %1 · W %2").arg(formatRate(r), formatRate(w));
    }
    case ColUser:
        return row.value(QStringLiteral("user")).toString();
    case ColState:
        return m_grouped ? QStringLiteral("—") : stateLabel(row.value(QStringLiteral("state")).toString());
    default:
        return {};
    }
}

QVariant ProcessTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case ColName:     return m_grouped ? tr("Application") : tr("Name");
    case ColPid:      return m_grouped ? tr("Procs") : tr("PID");
    case ColCategory: return tr("Type");
    case ColCpu:      return tr("CPU");
    case ColMemory:   return tr("Memory");
    case ColDisk:     return tr("Disk");
    case ColUser:     return tr("User");
    case ColState:    return tr("State");
    default:          return {};
    }
}

// ── ProcessFilterProxyModel ─────────────────────────────────────────────────

ProcessFilterProxyModel::ProcessFilterProxyModel(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setSortRole(Qt::UserRole);
}

void ProcessFilterProxyModel::setSearchText(const QString &text)
{
    const QString trimmed = text.trimmed().toLower();
    if (m_searchText == trimmed)
        return;
    beginFilterChange();
    m_searchText = trimmed;
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
}

void ProcessFilterProxyModel::setCategoryFilter(const QString &category)
{
    if (m_categoryFilter == category)
        return;
    beginFilterChange();
    m_categoryFilter = category;
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
}

void ProcessFilterProxyModel::setUserFilter(const QString &user)
{
    if (m_userFilter == user)
        return;
    beginFilterChange();
    m_userFilter = user;
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
}

void ProcessFilterProxyModel::setTreeMode(bool tree)
{
    m_treeMode = tree;
}

void ProcessFilterProxyModel::setDrilldown(const QString &desktopId, const QVariantList &pids)
{
    beginFilterChange();
    m_drilldownDesktopId = desktopId;
    m_drilldownPids.clear();
    for (const QVariant &v : pids)
        m_drilldownPids.append(v.toLongLong());
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
}

bool ProcessFilterProxyModel::filterAcceptsRow(int sourceRow, const QModelIndex &) const
{
    const auto *model = qobject_cast<ProcessTableModel *>(sourceModel());
    if (!model)
        return true;
    const QVariantMap row = model->processAt(sourceRow);
    if (m_categoryFilter != QLatin1String("all")
        && row.value(QStringLiteral("category")).toString() != m_categoryFilter) {
        return false;
    }
    if (!m_userFilter.isEmpty() && row.value(QStringLiteral("user")).toString() != m_userFilter)
        return false;
    if (!m_drilldownDesktopId.isEmpty()) {
        if (row.value(QStringLiteral("desktopId")).toString() != m_drilldownDesktopId)
            return false;
    } else if (!m_drilldownPids.isEmpty()) {
        if (!m_drilldownPids.contains(row.value(QStringLiteral("pid")).toLongLong()))
            return false;
    }
    if (m_searchText.isEmpty())
        return true;
    const QString haystack = (
        row.value(QStringLiteral("appName")).toString() + QLatin1Char(' ') +
        row.value(QStringLiteral("name")).toString() + QLatin1Char(' ') +
        row.value(QStringLiteral("command")).toString() + QLatin1Char(' ') +
        row.value(QStringLiteral("user")).toString() + QLatin1Char(' ') +
        QString::number(row.value(QStringLiteral("pid")).toLongLong())
    ).toLower();
    return haystack.contains(m_searchText);
}

bool ProcessFilterProxyModel::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
    if (m_treeMode)
        return left.row() < right.row();
    const QVariant l = sourceModel()->data(left, Qt::UserRole);
    const QVariant r = sourceModel()->data(right, Qt::UserRole);
    if (l.metaType().id() == QMetaType::Double || l.metaType().id() == QMetaType::LongLong)
        return l.toDouble() < r.toDouble();
    return l.toString().localeAwareCompare(r.toString()) < 0;
}

// ── SimpleListTableModel ────────────────────────────────────────────────────

SimpleListTableModel::SimpleListTableModel(QStringList headers, QObject *parent)
    : QAbstractTableModel(parent)
    , m_headers(std::move(headers))
{
}

void SimpleListTableModel::setRows(const QList<QStringList> &displayRows, const QVariantList &rawRows)
{
    beginResetModel();
    m_displayRows = displayRows;
    m_rawRows = rawRows;
    endResetModel();
}

QVariantMap SimpleListTableModel::rawAt(int row) const
{
    if (row < 0 || row >= m_rawRows.size())
        return {};
    return m_rawRows.at(row).toMap();
}

int SimpleListTableModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_displayRows.size();
}

int SimpleListTableModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_headers.size();
}

QVariant SimpleListTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || role != Qt::DisplayRole)
        return {};
    if (index.row() < 0 || index.row() >= m_displayRows.size())
        return {};
    const QStringList &row = m_displayRows.at(index.row());
    return index.column() < row.size() ? row.at(index.column()) : QVariant{};
}

QVariant SimpleListTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    return section >= 0 && section < m_headers.size() ? m_headers.at(section) : QVariant{};
}

// ── ServiceFilterProxyModel ─────────────────────────────────────────────────

ServiceFilterProxyModel::ServiceFilterProxyModel(QObject *parent)
    : QSortFilterProxyModel(parent)
{
}

void ServiceFilterProxyModel::setSearchText(const QString &text)
{
    beginFilterChange();
    m_searchText = text.trimmed();
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
}

void ServiceFilterProxyModel::setScopeFilter(const QString &scope)
{
    beginFilterChange();
    m_scopeFilter = scope;
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
}

bool ServiceFilterProxyModel::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    auto *model = qobject_cast<SimpleListTableModel *>(sourceModel());
    if (!model)
        return true;

    const QVariantMap raw = model->rawAt(sourceRow);
    const QString scope = raw.value(QStringLiteral("scope")).toString().toLower();
    const QString health = raw.value(QStringLiteral("healthState")).toString().toLower();

    if (m_scopeFilter == QLatin1String("user") && scope != QLatin1String("user"))
        return false;
    if (m_scopeFilter == QLatin1String("system") && scope != QLatin1String("system"))
        return false;
    if (m_scopeFilter == QLatin1String("issues")
        && health != QLatin1String("failed")
        && health != QLatin1String("warning"))
        return false;

    if (m_searchText.isEmpty())
        return true;

    const int cols = model->columnCount(sourceParent);
    for (int c = 0; c < cols; ++c) {
        const QString cell = model->index(sourceRow, c, sourceParent).data(Qt::DisplayRole).toString();
        if (cell.contains(m_searchText, Qt::CaseInsensitive))
            return true;
    }
    return false;
}

// ── SystemMonitorWindow ─────────────────────────────────────────────────────

SystemMonitorWindow::SystemMonitorWindow(const QString &initialPage, QWidget *parent)
    : QMainWindow(parent)
    , m_perf(new PerformanceController(this))
    , m_tasks(new TaskManagerController(this))
    , m_diagnostics(new MeoDiagnostics::DiagnosticsController(m_perf, m_tasks, this))
{
    m_perf->enableBackgroundSampling();

    setWindowTitle(tr("System Monitor"));
    resize(1120, 740);
    setMinimumSize(780, 520);

    setupUi();
    applyTheme();

    connect(QApplication::styleHints(), &QStyleHints::colorSchemeChanged,
            this, &SystemMonitorWindow::applyTheme);
    m_kdeGlobalsWatcher = KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("kdeglobals")));
    connect(m_kdeGlobalsWatcher.data(), &KConfigWatcher::configChanged, this,
            [this](const KConfigGroup &group, const QByteArrayList &) {
                if (group.name() == QLatin1String("General"))
                    applyTheme();
            });
    connect(m_tasks, &TaskManagerController::dataChanged, this, [this] {
        updateProcesses();
        updateUsers();
    });
    connect(m_tasks, &TaskManagerController::selectedProcessDetailsChanged,
            this, &SystemMonitorWindow::updateProcessDetails);
    connect(m_tasks, &TaskManagerController::startupAppsChanged,
            this, &SystemMonitorWindow::updateStartup);
    connect(m_tasks, &TaskManagerController::servicesChanged,
            this, &SystemMonitorWindow::updateServices);
    connect(m_tasks, &TaskManagerController::serviceDetailsChanged,
            this, &SystemMonitorWindow::updateServiceActionBar);
    connect(m_tasks, &TaskManagerController::actionErrorChanged, this, [this] {
        if (!m_tasks->actionError().isEmpty())
            QMessageBox::warning(this, tr("Action failed"), m_tasks->actionError());
    });
    connect(m_perf, &PerformanceController::metricsChanged,
            this, &SystemMonitorWindow::updatePerformance);
    connect(m_diagnostics, &MeoDiagnostics::DiagnosticsController::healthChanged,
            this, &SystemMonitorWindow::updateHealth);
    connect(m_diagnostics->serviceAuditor(), &MeoDiagnostics::ServiceAuditor::auditUpdated,
            this, &SystemMonitorWindow::updateServices);

    refreshPowerProfiles();
    switchToPage(initialPage);
}

SystemMonitorWindow::~SystemMonitorWindow()
{
    m_diagnostics->setActive(false);
    m_perf->unsubscribe(QStringLiteral("native-perf"));
    m_tasks->unsubscribe(QStringLiteral("native-tasks"));
}

void SystemMonitorWindow::setupUi()
{
    auto *central = new QWidget(this);
    auto *rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(18, 14, 18, 14);
    rootLayout->setSpacing(12);

    // ── Header ──────────────────────────────────────────────────────────────
    auto *headerLayout = new QHBoxLayout();
    headerLayout->setSpacing(12);

    auto *titleBox = new QVBoxLayout();
    titleBox->setSpacing(2);
    m_titleLabel = new QLabel(tr("System Monitor"), central);
    m_titleLabel->setObjectName(QStringLiteral("headerTitle"));
    m_subtitleLabel = new QLabel(tr("Loading…"), central);
    m_subtitleLabel->setObjectName(QStringLiteral("headerSubtitle"));
    titleBox->addWidget(m_titleLabel);
    titleBox->addWidget(m_subtitleLabel);
    headerLayout->addLayout(titleBox);

    m_navBar = new PixelNavBar(central);
    m_navBar->setTabs({
        {QStringLiteral("health"),      tr("Health")},
        {QStringLiteral("processes"),   tr("Processes")},
        {QStringLiteral("performance"), tr("Performance")},
        {QStringLiteral("startup"),     tr("Startup")},
        {QStringLiteral("services"),    tr("Services")},
        {QStringLiteral("users"),       tr("Users")},
        {QStringLiteral("details"),     tr("Details")},
    });
    connect(m_navBar, &PixelNavBar::tabSelected, this, [this](int idx) {
        static const char *names[] = {"health", "processes", "performance", "startup", "services", "users", "details"};
        if (idx >= 0 && idx < 7)
            switchToPage(QLatin1String(names[idx]));
    });
    headerLayout->addWidget(m_navBar, 1);

    auto *refreshPair = new QHBoxLayout();
    refreshPair->setSpacing(2);
    m_refreshBtn = new QPushButton(tr("Refresh"), central);
    m_refreshBtn->setObjectName(QStringLiteral("splitLeftBtn"));
    m_refreshMenuBtn = new QPushButton(QStringLiteral("▾"), central);
    m_refreshMenuBtn->setObjectName(QStringLiteral("splitRightBtn"));
    m_refreshMenuBtn->setFixedWidth(30);
    m_refreshMenuBtn->setToolTip(tr("Refresh options & update speed"));

    m_refreshMenu = new QMenu(m_refreshMenuBtn);
    QAction *refreshNowAct = m_refreshMenu->addAction(tr("Refresh now"));
    connect(refreshNowAct, &QAction::triggered, m_refreshBtn, &QPushButton::click);
    m_refreshMenu->addSeparator();

    auto *speedGroup = new QActionGroup(m_refreshMenu);
    speedGroup->setExclusive(true);
    static const QPair<QString, int> speedOpts[] = {
        {tr("Update every 0.5 s"), 500},
        {tr("Update every 1 s"),   1000},
        {tr("Update every 2 s"),   2000},
        {tr("Update every 5 s"),   5000},
        {tr("Pause updates"),      0},
    };
    for (const auto &opt : speedOpts) {
        QAction *act = m_refreshMenu->addAction(opt.first);
        act->setCheckable(true);
        act->setData(opt.second);
        if (opt.second == 1000)
            act->setChecked(true);
        speedGroup->addAction(act);
    }
    connect(speedGroup, &QActionGroup::triggered, this, [this](QAction *act) {
        const int interval = act->data().toInt();
        const bool paused = interval <= 0;
        m_perf->setPaused(paused);
        m_tasks->setPaused(paused);
        if (!paused) {
            m_perf->setRefreshInterval(interval);
            m_tasks->setRefreshInterval(interval);
        }
        updateHeader();
    });
    const QString drkonqiBin = QStandardPaths::findExecutable(QStringLiteral("drkonqi-coredump-gui"));
    const QString ksystemlogBin = QStandardPaths::findExecutable(QStringLiteral("ksystemlog"));
    if (!drkonqiBin.isEmpty() || !ksystemlogBin.isEmpty()) {
        m_refreshMenu->addSeparator();
        if (!drkonqiBin.isEmpty()) {
            QAction *crashAct = m_refreshMenu->addAction(tr("Open Crash Viewer (DrKonqi)"));
            connect(crashAct, &QAction::triggered, this, [drkonqiBin] {
                QProcess::startDetached(drkonqiBin, {});
            });
        }
        if (!ksystemlogBin.isEmpty()) {
            QAction *logAct = m_refreshMenu->addAction(tr("Open System Logs (KSystemLog)"));
            connect(logAct, &QAction::triggered, this, [ksystemlogBin] {
                QProcess::startDetached(ksystemlogBin, {});
            });
        }
    }

    connect(m_refreshMenuBtn, &QPushButton::clicked, this, [this] {
        m_refreshMenu->popup(m_refreshMenuBtn->mapToGlobal(QPoint(0, m_refreshMenuBtn->height() + 4)));
    });

    refreshPair->addWidget(m_refreshBtn);
    refreshPair->addWidget(m_refreshMenuBtn);
    auto *askAiBtn = new QPushButton(tr("Ask Meo AI"), central);
    askAiBtn->setObjectName(QStringLiteral("tonalBtn"));
    askAiBtn->setToolTip(tr("Ask Meo AI about current system health and diagnostics"));
    connect(askAiBtn, &QPushButton::clicked, this, [this] {
        const QString status = m_healthStatusBadge ? m_healthStatusBadge->text() : QString();
        const QString headline = m_healthHeadlineLabel ? m_healthHeadlineLabel->text() : QString();
        const QString summary = m_healthSummaryLabel ? m_healthSummaryLabel->text() : QString();
        const QString prompt = tr("Analyze my MeoArch system monitor status (%1): %2 — %3. "
                                  "What should I check or fix?")
                                   .arg(status, headline, summary);
        QUrl url(QStringLiteral("meoai://ask"));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("prompt"), prompt);
        url.setQuery(query);
        QDesktopServices::openUrl(url);
    });
    headerLayout->addWidget(askAiBtn);
    headerLayout->addLayout(refreshPair);

    rootLayout->addLayout(headerLayout);

    m_stack = new QStackedWidget(central);
    rootLayout->addWidget(m_stack, 1);

    // ── 0: Health ───────────────────────────────────────────────────────────
    auto *healthScroll = new QScrollArea(m_stack);
    healthScroll->setWidgetResizable(true);
    healthScroll->setFrameShape(QFrame::NoFrame);
    auto *healthPage = new QWidget(healthScroll);
    auto *healthLayout = new QVBoxLayout(healthPage);
    healthLayout->setContentsMargins(0, 0, 4, 0);
    healthLayout->setSpacing(12);

    auto *heroCard = new QFrame(healthPage);
    heroCard->setObjectName(QStringLiteral("heroCard"));
    auto *heroLayout = new QHBoxLayout(heroCard);
    heroLayout->setContentsMargins(22, 20, 22, 20);
    heroLayout->setSpacing(18);

    auto *heroLeft = new QVBoxLayout();
    heroLeft->setSpacing(6);
    auto *heroTopRow = new QHBoxLayout();
    heroTopRow->setSpacing(10);
    m_healthStatusBadge = new QLabel(tr("Scanning"), heroCard);
    m_healthStatusBadge->setObjectName(QStringLiteral("statusBadge"));
    m_healthScanTimeLabel = new QLabel(tr("Last scan: —"), heroCard);
    m_healthScanTimeLabel->setObjectName(QStringLiteral("mutedText"));
    heroTopRow->addWidget(m_healthStatusBadge);
    heroTopRow->addWidget(m_healthScanTimeLabel);
    heroTopRow->addStretch(1);

    m_healthHeadlineLabel = new QLabel(tr("Scanning system health…"), heroCard);
    m_healthHeadlineLabel->setObjectName(QStringLiteral("sectionTitle"));
    m_healthSummaryLabel = new QLabel(tr("Collecting performance metrics and auditing systemd services."), heroCard);
    m_healthSummaryLabel->setObjectName(QStringLiteral("mutedText"));
    m_healthSummaryLabel->setWordWrap(true);
    heroLeft->addLayout(heroTopRow);
    heroLeft->addWidget(m_healthHeadlineLabel);
    heroLeft->addWidget(m_healthSummaryLabel);
    heroLayout->addLayout(heroLeft, 1);

    auto *heroRight = new QHBoxLayout();
    heroRight->setSpacing(12);
    auto makeCountBox = [&](const QString &label, QLabel **outCount) {
        auto *box = new QVBoxLayout();
        box->setSpacing(2);
        auto *val = new QLabel(QStringLiteral("0"), heroCard);
        val->setObjectName(QStringLiteral("heroMetric"));
        val->setAlignment(Qt::AlignCenter);
        auto *cap = new QLabel(label, heroCard);
        cap->setObjectName(QStringLiteral("mutedText"));
        cap->setAlignment(Qt::AlignCenter);
        box->addWidget(val);
        box->addWidget(cap);
        heroRight->addLayout(box);
        *outCount = val;
    };
    makeCountBox(tr("Critical"), &m_healthCriticalCountLabel);
    makeCountBox(tr("Warnings"), &m_healthWarningCountLabel);
    makeCountBox(tr("Info"), &m_healthInfoCountLabel);

    m_healthScanBtn = new QPushButton(tr("Scan now"), heroCard);
    m_healthScanBtn->setObjectName(QStringLiteral("filledBtn"));
    connect(m_healthScanBtn, &QPushButton::clicked, this, [this] { m_diagnostics->scanNow(); });
    heroRight->addWidget(m_healthScanBtn);
    heroLayout->addLayout(heroRight);
    healthLayout->addWidget(heroCard);

    auto *summaryGrid = new QGridLayout();
    summaryGrid->setSpacing(12);
    static const char *cardTitles[] = {"CPU", "Memory", "Services", "Pressure (PSI)", "GPU", "Storage"};
    for (int i = 0; i < 6; ++i) {
        auto *card = new QFrame(healthPage);
        card->setObjectName(QStringLiteral("metricTile"));
        auto *vbox = new QVBoxLayout(card);
        vbox->setContentsMargins(16, 14, 16, 14);
        vbox->setSpacing(4);
        auto *topRow = new QHBoxLayout();
        m_healthCards[i].title = new QLabel(tr(cardTitles[i]), card);
        m_healthCards[i].title->setObjectName(QStringLiteral("mutedText"));
        m_healthCards[i].status = new QLabel(tr("Scanning"), card);
        m_healthCards[i].status->setObjectName(QStringLiteral("mutedText"));
        topRow->addWidget(m_healthCards[i].title, 1);
        topRow->addWidget(m_healthCards[i].status);
        m_healthCards[i].value = new QLabel(QStringLiteral("—"), card);
        m_healthCards[i].value->setObjectName(QStringLiteral("heroMetric"));
        m_healthCards[i].detail = new QLabel(QStringLiteral("—"), card);
        m_healthCards[i].detail->setObjectName(QStringLiteral("mutedText"));
        m_healthCards[i].detail->setWordWrap(true);
        vbox->addLayout(topRow);
        vbox->addWidget(m_healthCards[i].value);
        vbox->addWidget(m_healthCards[i].detail);
        summaryGrid->addWidget(card, i / 3, i % 3);
    }
    healthLayout->addLayout(summaryGrid);

    auto *issuesHeader = new QLabel(tr("Issues to review"), healthPage);
    issuesHeader->setObjectName(QStringLiteral("sectionTitle"));
    healthLayout->addWidget(issuesHeader);

    m_healthIssuesContainer = new QWidget(healthPage);
    m_healthIssuesLayout = new QVBoxLayout(m_healthIssuesContainer);
    m_healthIssuesLayout->setContentsMargins(0, 0, 0, 0);
    m_healthIssuesLayout->setSpacing(2);
    healthLayout->addWidget(m_healthIssuesContainer);
    healthLayout->addStretch(1);

    healthScroll->setWidget(healthPage);
    m_stack->addWidget(healthScroll);

    // ── 1: Processes ────────────────────────────────────────────────────────
    auto *processesPage = new QWidget(m_stack);
    auto *procLayout = new QVBoxLayout(processesPage);
    procLayout->setContentsMargins(0, 0, 0, 0);
    procLayout->setSpacing(10);

    // User filter banner
    m_userBanner = new QFrame(processesPage);
    m_userBanner->setObjectName(QStringLiteral("bannerFrame"));
    m_userBanner->setVisible(false);
    auto *ubLayout = new QHBoxLayout(m_userBanner);
    ubLayout->setContentsMargins(12, 6, 12, 6);
    m_userBannerLabel = new QLabel(m_userBanner);
    auto *clearUserBtn = new QPushButton(tr("Show all users"), m_userBanner);
    clearUserBtn->setObjectName(QStringLiteral("pillBtn"));
    connect(clearUserBtn, &QPushButton::clicked, this, [this] {
        m_userFilter.clear();
        m_userBanner->setVisible(false);
        m_processProxy->setUserFilter({});
    });
    ubLayout->addWidget(m_userBannerLabel, 1);
    ubLayout->addWidget(clearUserBtn);
    procLayout->addWidget(m_userBanner);

    // Drilldown banner
    m_drilldownBanner = new QFrame(processesPage);
    m_drilldownBanner->setObjectName(QStringLiteral("bannerFrame"));
    m_drilldownBanner->setVisible(false);
    auto *dbLayout = new QHBoxLayout(m_drilldownBanner);
    dbLayout->setContentsMargins(12, 6, 12, 6);
    m_drilldownBannerLabel = new QLabel(m_drilldownBanner);
    auto *backGroupBtn = new QPushButton(tr("Back to all apps"), m_drilldownBanner);
    backGroupBtn->setObjectName(QStringLiteral("pillBtn"));
    connect(backGroupBtn, &QPushButton::clicked, this, [this] {
        m_drilldownDesktopId.clear();
        m_drilldownPids.clear();
        m_drilldownLabel.clear();
        m_drilldownBanner->setVisible(false);
        m_processProxy->setDrilldown({}, {});
        m_groupMode = true;
        m_groupModeBtn->setChecked(true);
        updateProcesses();
    });
    dbLayout->addWidget(m_drilldownBannerLabel, 1);
    dbLayout->addWidget(backGroupBtn);
    procLayout->addWidget(m_drilldownBanner);

    auto *filterBar = new QHBoxLayout();
    filterBar->setSpacing(6);

    m_searchEdit = new QLineEdit(processesPage);
    m_searchEdit->setPlaceholderText(tr("Search process, PID, command, or user (Ctrl+F)"));
    m_searchEdit->setClearButtonEnabled(true);
    filterBar->addWidget(m_searchEdit, 1);

    const QList<QPair<QString, QString>> categories = {
        {QStringLiteral("all"), tr("All")},
        {QStringLiteral("app"), tr("Apps")},
        {QStringLiteral("background"), tr("Background")},
        {QStringLiteral("system"), tr("System")},
    };
    for (const auto &cat : categories) {
        auto *btn = new QPushButton(cat.second, processesPage);
        btn->setCheckable(true);
        btn->setProperty("categoryId", cat.first);
        btn->setObjectName(QStringLiteral("filterChip"));
        btn->setChecked(cat.first == QLatin1String("all"));
        connect(btn, &QPushButton::clicked, this, [this, id = cat.first] { setCategory(id); });
        filterBar->addWidget(btn);
        m_categoryButtons.append(btn);
    }

    m_groupModeBtn = new QPushButton(tr("Group"), processesPage);
    m_groupModeBtn->setCheckable(true);
    m_groupModeBtn->setChecked(true);
    m_groupModeBtn->setObjectName(QStringLiteral("filterChip"));
    connect(m_groupModeBtn, &QPushButton::clicked, this, [this](bool checked) {
        m_groupMode = checked;
        if (m_groupMode) {
            m_treeMode = false;
            m_treeModeBtn->setChecked(false);
            m_processProxy->setTreeMode(false);
        }
        updateProcesses();
    });
    filterBar->addWidget(m_groupModeBtn);

    m_treeModeBtn = new QPushButton(tr("Tree"), processesPage);
    m_treeModeBtn->setCheckable(true);
    m_treeModeBtn->setObjectName(QStringLiteral("filterChip"));
    connect(m_treeModeBtn, &QPushButton::clicked, this, [this](bool checked) {
        m_treeMode = checked;
        m_processProxy->setTreeMode(checked);
        if (m_treeMode) {
            m_groupMode = false;
            m_groupModeBtn->setChecked(false);
            m_drilldownDesktopId.clear();
            m_drilldownPids.clear();
            m_drilldownBanner->setVisible(false);
            m_processProxy->setDrilldown({}, {});
        }
        updateProcesses();
    });
    filterBar->addWidget(m_treeModeBtn);
    procLayout->addLayout(filterBar);

    m_processModel = new ProcessTableModel(this);
    m_processProxy = new ProcessFilterProxyModel(this);
    m_processProxy->setSourceModel(m_processModel);

    m_processTable = new QTableView(processesPage);
    m_processTable->setModel(m_processProxy);
    m_processTable->setSortingEnabled(true);
    m_processTable->sortByColumn(ProcessTableModel::ColCpu, Qt::DescendingOrder);
    m_processTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_processTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_processTable->setAlternatingRowColors(true);
    m_processTable->setShowGrid(false);
    m_processTable->verticalHeader()->setVisible(false);
    m_processTable->verticalHeader()->setDefaultSectionSize(34);
    m_processTable->horizontalHeader()->setSectionResizeMode(ProcessTableModel::ColName, QHeaderView::Stretch);
    m_processTable->setColumnWidth(ProcessTableModel::ColPid, 72);
    m_processTable->setColumnWidth(ProcessTableModel::ColCategory, 92);
    m_processTable->setColumnWidth(ProcessTableModel::ColCpu, 76);
    m_processTable->setColumnWidth(ProcessTableModel::ColMemory, 92);
    m_processTable->setColumnWidth(ProcessTableModel::ColDisk, 145);
    m_processTable->setColumnWidth(ProcessTableModel::ColUser, 92);
    m_processTable->setColumnWidth(ProcessTableModel::ColState, 88);
    procLayout->addWidget(m_processTable, 1);

    // Double-clicking a grouped app drills down into its processes
    connect(m_processTable, &QTableView::doubleClicked, this, [this](const QModelIndex &proxyIdx) {
        const QModelIndex srcIdx = m_processProxy->mapToSource(proxyIdx);
        const QVariantMap proc = m_processModel->processAt(srcIdx.row());
        if (m_groupMode) {
            m_drilldownDesktopId = proc.value(QStringLiteral("desktopId")).toString();
            m_drilldownPids = proc.value(QStringLiteral("pids")).toList();
            if (m_drilldownPids.isEmpty())
                m_drilldownPids = {proc.value(QStringLiteral("pid"))};
            m_drilldownLabel = proc.value(QStringLiteral("appName")).toString().isEmpty()
                ? proc.value(QStringLiteral("name")).toString()
                : proc.value(QStringLiteral("appName")).toString();
            m_drilldownBannerLabel->setText(tr("Showing processes for %1").arg(m_drilldownLabel));
            m_drilldownBanner->setVisible(true);
            m_groupMode = false;
            m_groupModeBtn->setChecked(false);
            m_processProxy->setDrilldown(m_drilldownDesktopId, m_drilldownPids);
            updateProcesses();
        } else {
            const qint64 pid = proc.value(QStringLiteral("pid")).toLongLong();
            if (pid > 0) {
                m_tasks->selectProcess(pid);
                switchToPage(QStringLiteral("details"));
            }
        }
    });

    auto *actionBar = new QFrame(processesPage);
    actionBar->setObjectName(QStringLiteral("cardFrame"));
    auto *actionLayout = new QHBoxLayout(actionBar);
    actionLayout->setContentsMargins(14, 10, 14, 10);
    actionLayout->setSpacing(6);

    m_selectedInfoLabel = new QLabel(tr("Select a process to manage"), actionBar);
    m_selectedInfoLabel->setObjectName(QStringLiteral("mutedText"));
    actionLayout->addWidget(m_selectedInfoLabel, 1);

    m_detailsBtn = new QPushButton(tr("Details"), actionBar);
    m_detailsBtn->setObjectName(QStringLiteral("pillBtn"));
    m_detailsBtn->setEnabled(false);
    connect(m_detailsBtn, &QPushButton::clicked, this, [this] {
        if (m_selectedPid > 0) {
            m_tasks->selectProcess(m_selectedPid);
            switchToPage(QStringLiteral("details"));
        }
    });
    actionLayout->addWidget(m_detailsBtn);

    m_efficiencyBtn = new QPushButton(tr("Efficiency"), actionBar);
    m_efficiencyBtn->setCheckable(true);
    m_efficiencyBtn->setObjectName(QStringLiteral("filterChip"));
    m_efficiencyBtn->setEnabled(false);
    connect(m_efficiencyBtn, &QPushButton::clicked, this, [this](bool checked) {
        if (m_selectedPid > 0)
            m_tasks->setProcessEfficiency(m_selectedPid, checked);
    });
    actionLayout->addWidget(m_efficiencyBtn);

    m_prioHighBtn = new QPushButton(tr("High"), actionBar);
    m_prioNormalBtn = new QPushButton(tr("Normal"), actionBar);
    m_prioLowBtn = new QPushButton(tr("Low"), actionBar);
    for (auto *b : {m_prioHighBtn, m_prioNormalBtn, m_prioLowBtn}) {
        b->setObjectName(QStringLiteral("pillBtn"));
        b->setEnabled(false);
        actionLayout->addWidget(b);
    }
    connect(m_prioHighBtn, &QPushButton::clicked, this, [this] { if (m_selectedPid > 0) m_tasks->setProcessPriority(m_selectedPid, -5); });
    connect(m_prioNormalBtn, &QPushButton::clicked, this, [this] { if (m_selectedPid > 0) m_tasks->setProcessPriority(m_selectedPid, 0); });
    connect(m_prioLowBtn, &QPushButton::clicked, this, [this] { if (m_selectedPid > 0) m_tasks->setProcessPriority(m_selectedPid, 10); });

    m_endTaskBtn = new QPushButton(tr("End task"), actionBar);
    m_endTaskBtn->setObjectName(QStringLiteral("tonalBtn"));
    m_endTaskBtn->setEnabled(false);
    actionLayout->addWidget(m_endTaskBtn);

    m_forceStopBtn = new QPushButton(tr("Force stop"), actionBar);
    m_forceStopBtn->setObjectName(QStringLiteral("dangerBtn"));
    m_forceStopBtn->setEnabled(false);
    actionLayout->addWidget(m_forceStopBtn);

    procLayout->addWidget(actionBar);
    m_stack->addWidget(processesPage);

    // ── 1: Performance ──────────────────────────────────────────────────────
    auto *perfPage = new QWidget(m_stack);
    auto *perfOuter = new QVBoxLayout(perfPage);
    perfOuter->setContentsMargins(0, 0, 0, 0);
    perfOuter->setSpacing(10);

    // Power profile bar
    auto *powerBar = new QHBoxLayout();
    powerBar->setSpacing(8);
    auto *powerLabel = new QLabel(tr("Power mode:"), perfPage);
    powerLabel->setObjectName(QStringLiteral("mutedText"));
    powerLabel->setProperty("powerLabel", true);
    powerBar->addWidget(powerLabel);
    for (const auto &prof : {QPair<QString, QString>{QStringLiteral("power-saver"), tr("Power saver")},
                              QPair<QString, QString>{QStringLiteral("balanced"), tr("Balanced")},
                              QPair<QString, QString>{QStringLiteral("performance"), tr("Performance")}}) {
        auto *btn = new QPushButton(prof.second, perfPage);
        btn->setCheckable(true);
        btn->setProperty("profileId", prof.first);
        btn->setObjectName(QStringLiteral("filterChip"));
        connect(btn, &QPushButton::clicked, this, [this, id = prof.first] { setPowerProfile(id); });
        powerBar->addWidget(btn);
        m_powerProfileBtns.append(btn);
    }
    powerBar->addStretch(1);
    perfOuter->addLayout(powerBar);

    auto *perfSplit = new QHBoxLayout();
    perfSplit->setSpacing(14);

    m_resourceList = new QListWidget(perfPage);
    m_resourceList->setFixedWidth(252);
    m_resourceList->setMouseTracking(true);
    m_resourceDelegate = new ResourceListDelegate(m_resourceList);
    m_resourceList->setItemDelegate(m_resourceDelegate);
    perfSplit->addWidget(m_resourceList);

    auto *detailScroll = new QScrollArea(perfPage);
    detailScroll->setWidgetResizable(true);
    detailScroll->setFrameShape(QFrame::NoFrame);
    auto *detailContainer = new QWidget(detailScroll);
    auto *detailLayout = new QVBoxLayout(detailContainer);
    detailLayout->setContentsMargins(4, 0, 4, 4);
    detailLayout->setSpacing(12);

    auto *detailHeader = new QHBoxLayout();
    auto *detailTitles = new QVBoxLayout();
    detailTitles->setSpacing(2);
    m_perfDetailTitle = new QLabel(QStringLiteral("CPU"), detailContainer);
    m_perfDetailTitle->setObjectName(QStringLiteral("sectionTitle"));
    m_perfDetailSubtitle = new QLabel(QStringLiteral("—"), detailContainer);
    m_perfDetailSubtitle->setObjectName(QStringLiteral("mutedText"));
    detailTitles->addWidget(m_perfDetailTitle);
    detailTitles->addWidget(m_perfDetailSubtitle);
    detailHeader->addLayout(detailTitles, 1);

    m_cpuOverallBtn = new QPushButton(tr("Overall"), detailContainer);
    m_cpuOverallBtn->setCheckable(true);
    m_cpuOverallBtn->setChecked(true);
    m_cpuOverallBtn->setObjectName(QStringLiteral("filterChip"));
    m_cpuCoresBtn = new QPushButton(tr("Logical cores"), detailContainer);
    m_cpuCoresBtn->setCheckable(true);
    m_cpuCoresBtn->setObjectName(QStringLiteral("filterChip"));
    connect(m_cpuOverallBtn, &QPushButton::clicked, this, [this] {
        m_cpuShowCores = false;
        m_cpuOverallBtn->setChecked(true);
        m_cpuCoresBtn->setChecked(false);
        updatePerformance();
    });
    connect(m_cpuCoresBtn, &QPushButton::clicked, this, [this] {
        m_cpuShowCores = true;
        m_cpuOverallBtn->setChecked(false);
        m_cpuCoresBtn->setChecked(true);
        updatePerformance();
    });
    detailHeader->addWidget(m_cpuOverallBtn);
    detailHeader->addWidget(m_cpuCoresBtn);

    auto *metricCol = new QVBoxLayout();
    metricCol->setAlignment(Qt::AlignRight);
    m_perfPrimaryMetric = new QLabel(QStringLiteral("—"), detailContainer);
    m_perfPrimaryMetric->setObjectName(QStringLiteral("heroMetric"));
    m_perfSecondaryMetric = new QLabel(QStringLiteral(""), detailContainer);
    m_perfSecondaryMetric->setObjectName(QStringLiteral("mutedText"));
    metricCol->addWidget(m_perfPrimaryMetric, 0, Qt::AlignRight);
    metricCol->addWidget(m_perfSecondaryMetric, 0, Qt::AlignRight);
    detailHeader->addLayout(metricCol);
    detailLayout->addLayout(detailHeader);

    auto *graphCard = new QFrame(detailContainer);
    graphCard->setObjectName(QStringLiteral("cardFrame"));
    auto *graphLayout = new QVBoxLayout(graphCard);
    graphLayout->setContentsMargins(14, 12, 14, 12);
    graphLayout->setSpacing(8);
    m_perfGraphCaption = new QLabel(tr("Utilization"), graphCard);
    m_perfGraphCaption->setObjectName(QStringLiteral("mutedText"));
    m_perfMainGraph = new SparklineWidget(graphCard);
    m_perfMainGraph->setMinimumHeight(210);
    m_perfMainGraph->setShowGrid(true);
    m_coreGrid = new CoreGridWidget(graphCard);
    m_coreGrid->setVisible(false);
    graphLayout->addWidget(m_perfGraphCaption);
    graphLayout->addWidget(m_perfMainGraph, 1);
    graphLayout->addWidget(m_coreGrid, 1);
    detailLayout->addWidget(graphCard, 1);

    auto *statsGrid = new QGridLayout();
    statsGrid->setSpacing(10);
    for (int i = 0; i < 6; ++i) {
        auto *card = new QFrame(detailContainer);
        card->setObjectName(QStringLiteral("cardFrame"));
        auto *vbox = new QVBoxLayout(card);
        vbox->setContentsMargins(14, 10, 14, 10);
        vbox->setSpacing(4);
        m_perfStatsLabels[i] = new QLabel(QStringLiteral("—"), card);
        m_perfStatsLabels[i]->setObjectName(QStringLiteral("mutedText"));
        m_perfStatsGrid[i] = new QLabel(QStringLiteral("—"), card);
        m_perfStatsGrid[i]->setObjectName(QStringLiteral("statValue"));
        vbox->addWidget(m_perfStatsLabels[i]);
        vbox->addWidget(m_perfStatsGrid[i]);
        statsGrid->addWidget(card, i / 3, i % 3);
    }
    detailLayout->addLayout(statsGrid);
    detailScroll->setWidget(detailContainer);
    perfSplit->addWidget(detailScroll, 1);
    perfOuter->addLayout(perfSplit, 1);
    m_stack->addWidget(perfPage);

    // ── 2: Startup ──────────────────────────────────────────────────────────
    auto *startupPage = new QWidget(m_stack);
    auto *startLayout = new QVBoxLayout(startupPage);
    startLayout->setContentsMargins(0, 0, 0, 0);
    startLayout->setSpacing(10);

    auto *startTop = new QHBoxLayout();
    m_startupSearch = new QLineEdit(startupPage);
    m_startupSearch->setPlaceholderText(tr("Filter startup applications"));
    m_startupSearch->setClearButtonEnabled(true);
    m_startupToggleBtn = new QPushButton(tr("Enable / Disable"), startupPage);
    m_startupToggleBtn->setObjectName(QStringLiteral("tonalBtn"));
    m_startupToggleBtn->setEnabled(false);
    startTop->addWidget(m_startupSearch, 1);
    startTop->addWidget(m_startupToggleBtn);
    startLayout->addLayout(startTop);

    m_startupModel = new SimpleListTableModel({tr("Application"), tr("Status"), tr("Command")}, this);
    m_startupProxy = new QSortFilterProxyModel(this);
    m_startupProxy->setSourceModel(m_startupModel);
    m_startupProxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
    m_startupProxy->setFilterKeyColumn(-1);
    connect(m_startupSearch, &QLineEdit::textChanged, m_startupProxy, &QSortFilterProxyModel::setFilterFixedString);

    m_startupTable = new QTableView(startupPage);
    m_startupTable->setModel(m_startupProxy);
    m_startupTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_startupTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_startupTable->setAlternatingRowColors(true);
    m_startupTable->setShowGrid(false);
    m_startupTable->verticalHeader()->setVisible(false);
    m_startupTable->verticalHeader()->setDefaultSectionSize(34);
    m_startupTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_startupTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    connect(m_startupTable->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] {
        m_startupToggleBtn->setEnabled(!m_startupTable->selectionModel()->selectedRows().isEmpty());
    });
    connect(m_startupToggleBtn, &QPushButton::clicked, this, [this] {
        const auto sel = m_startupTable->selectionModel()->selectedRows();
        if (sel.isEmpty()) return;
        const auto raw = m_startupModel->rawAt(m_startupProxy->mapToSource(sel.first()).row());
        const QString id = raw.value(QStringLiteral("desktopId")).toString();
        const bool enabled = raw.value(QStringLiteral("enabled")).toBool();
        if (!id.isEmpty())
            m_tasks->setStartupEnabled(id, !enabled);
    });
    startLayout->addWidget(m_startupTable, 1);
    m_stack->addWidget(startupPage);

    // ── 4: Services ─────────────────────────────────────────────────────────
    auto *servicesPage = new QWidget(m_stack);
    auto *svcLayout = new QVBoxLayout(servicesPage);
    svcLayout->setContentsMargins(0, 0, 0, 0);
    svcLayout->setSpacing(10);

    auto *svcTop = new QHBoxLayout();
    svcTop->setSpacing(8);
    m_serviceSearch = new QLineEdit(servicesPage);
    m_serviceSearch->setPlaceholderText(tr("Filter systemd user and system services"));
    m_serviceSearch->setClearButtonEnabled(true);
    svcTop->addWidget(m_serviceSearch, 1);

    static const QPair<QString, QString> svcFilters[] = {
        {QStringLiteral("all"),    tr("All")},
        {QStringLiteral("user"),   tr("User Services")},
        {QStringLiteral("system"), tr("System Services")},
        {QStringLiteral("issues"), tr("Issues")},
    };
    for (const auto &f : svcFilters) {
        auto *btn = new QPushButton(f.second, servicesPage);
        btn->setObjectName(QStringLiteral("filterChip"));
        btn->setCheckable(true);
        btn->setChecked(f.first == QLatin1String("all"));
        btn->setProperty("serviceFilterId", f.first);
        connect(btn, &QPushButton::clicked, this, [this, id = f.first] { setServiceFilter(id); });
        svcTop->addWidget(btn);
        m_serviceFilterButtons.append(btn);
    }
    svcLayout->addLayout(svcTop);

    m_serviceModel = new SimpleListTableModel(
        {tr("Unit"), tr("Scope"), tr("Health"), tr("Active"), tr("Substate"), tr("Restarts"), tr("Description")},
        this);
    m_serviceProxy = new ServiceFilterProxyModel(this);
    m_serviceProxy->setSourceModel(m_serviceModel);
    connect(m_serviceSearch, &QLineEdit::textChanged, m_serviceProxy, &ServiceFilterProxyModel::setSearchText);

    m_serviceTable = new QTableView(servicesPage);
    m_serviceTable->setModel(m_serviceProxy);
    m_serviceTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_serviceTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_serviceTable->setAlternatingRowColors(true);
    m_serviceTable->setShowGrid(false);
    m_serviceTable->verticalHeader()->setVisible(false);
    m_serviceTable->verticalHeader()->setDefaultSectionSize(34);
    m_serviceTable->setColumnWidth(0, 260);
    m_serviceTable->setColumnWidth(1, 125);
    m_serviceTable->setColumnWidth(2, 110);
    m_serviceTable->setColumnWidth(3, 80);
    m_serviceTable->setColumnWidth(4, 90);
    m_serviceTable->setColumnWidth(5, 75);
    m_serviceTable->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Stretch);
    svcLayout->addWidget(m_serviceTable, 1);

    auto *svcBar = new QFrame(servicesPage);
    svcBar->setObjectName(QStringLiteral("cardFrame"));
    auto *svcBarLayout = new QHBoxLayout(svcBar);
    svcBarLayout->setContentsMargins(14, 10, 14, 10);
    auto *svcInfoCol = new QVBoxLayout();
    svcInfoCol->setSpacing(2);
    m_svcDetailLabel = new QLabel(tr("Select a service to inspect or manage"), svcBar);
    m_svcDetailLabel->setObjectName(QStringLiteral("statValue"));
    m_svcAuditLabel = new QLabel(tr("User services can be controlled here; system services are read-only without administrator privileges."), svcBar);
    m_svcAuditLabel->setObjectName(QStringLiteral("mutedText"));
    m_svcAuditLabel->setWordWrap(true);
    svcInfoCol->addWidget(m_svcDetailLabel);
    svcInfoCol->addWidget(m_svcAuditLabel);

    m_svcStartBtn = new QPushButton(tr("Start"), svcBar);
    m_svcStopBtn = new QPushButton(tr("Stop"), svcBar);
    m_svcRestartBtn = new QPushButton(tr("Restart"), svcBar);
    for (auto *b : {m_svcStartBtn, m_svcStopBtn, m_svcRestartBtn}) {
        b->setObjectName(QStringLiteral("tonalBtn"));
        b->setEnabled(false);
    }
    svcBarLayout->addLayout(svcInfoCol, 1);
    svcBarLayout->addWidget(m_svcStartBtn);
    svcBarLayout->addWidget(m_svcStopBtn);
    svcBarLayout->addWidget(m_svcRestartBtn);
    svcLayout->addWidget(svcBar);

    auto selectedServiceUnit = [this]() -> QPair<QString, QString> {
        const auto sel = m_serviceTable->selectionModel()->selectedRows();
        if (sel.isEmpty()) return {};
        const auto raw = m_serviceModel->rawAt(m_serviceProxy->mapToSource(sel.first()).row());
        return {raw.value(QStringLiteral("unit")).toString(),
                raw.value(QStringLiteral("scope")).toString()};
    };
    connect(m_serviceTable->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this, selectedServiceUnit] {
        const auto pair = selectedServiceUnit();
        if (!pair.first.isEmpty())
            m_tasks->selectService(pair.first, pair.second);
        updateServiceActionBar();
    });
    connect(m_svcStartBtn, &QPushButton::clicked, this, [this, selectedServiceUnit] {
        const auto u = selectedServiceUnit();
        if (!u.first.isEmpty()) m_tasks->serviceAction(u.first, QStringLiteral("start"), u.second);
    });
    connect(m_svcStopBtn, &QPushButton::clicked, this, [this, selectedServiceUnit] {
        const auto u = selectedServiceUnit();
        if (!u.first.isEmpty()) m_tasks->serviceAction(u.first, QStringLiteral("stop"), u.second);
    });
    connect(m_svcRestartBtn, &QPushButton::clicked, this, [this, selectedServiceUnit] {
        const auto u = selectedServiceUnit();
        if (!u.first.isEmpty()) m_tasks->serviceAction(u.first, QStringLiteral("restart"), u.second);
    });
    m_stack->addWidget(servicesPage);

    // ── 4: Users ────────────────────────────────────────────────────────────
    auto *usersPage = new QWidget(m_stack);
    auto *usersLayout = new QVBoxLayout(usersPage);
    usersLayout->setContentsMargins(0, 0, 0, 0);
    usersLayout->setSpacing(10);

    m_userModel = new SimpleListTableModel({tr("User"), tr("Processes"), tr("CPU"), tr("Memory")}, this);
    m_userTable = new QTableView(usersPage);
    m_userTable->setModel(m_userModel);
    m_userTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_userTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_userTable->setAlternatingRowColors(true);
    m_userTable->setShowGrid(false);
    m_userTable->verticalHeader()->setVisible(false);
    m_userTable->verticalHeader()->setDefaultSectionSize(34);
    m_userTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    usersLayout->addWidget(m_userTable, 1);

    auto *userBar = new QHBoxLayout();
    userBar->addStretch(1);
    m_userViewProcsBtn = new QPushButton(tr("View user's processes"), usersPage);
    m_userViewProcsBtn->setObjectName(QStringLiteral("tonalBtn"));
    m_userViewProcsBtn->setEnabled(false);
    connect(m_userTable->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] {
        m_userViewProcsBtn->setEnabled(!m_userTable->selectionModel()->selectedRows().isEmpty());
    });
    connect(m_userViewProcsBtn, &QPushButton::clicked, this, [this] {
        const auto sel = m_userTable->selectionModel()->selectedRows();
        if (sel.isEmpty()) return;
        const auto raw = m_userModel->rawAt(sel.first().row());
        m_userFilter = raw.value(QStringLiteral("user")).toString();
        m_userBannerLabel->setText(tr("Processes for %1").arg(m_userFilter));
        m_userBanner->setVisible(!m_userFilter.isEmpty());
        m_groupMode = false;
        m_treeMode = false;
        m_groupModeBtn->setChecked(false);
        m_treeModeBtn->setChecked(false);
        m_processProxy->setUserFilter(m_userFilter);
        switchToPage(QStringLiteral("processes"));
    });
    userBar->addWidget(m_userViewProcsBtn);
    usersLayout->addLayout(userBar);
    m_stack->addWidget(usersPage);

    // ── 5: Details ──────────────────────────────────────────────────────────
    auto *detailsPage = new QWidget(m_stack);
    auto *detLayout = new QVBoxLayout(detailsPage);
    detLayout->setContentsMargins(0, 0, 0, 0);
    detLayout->setSpacing(12);

    m_detailTitle = new QLabel(tr("No process selected"), detailsPage);
    m_detailTitle->setObjectName(QStringLiteral("sectionTitle"));
    m_detailSubtitle = new QLabel(tr("Double-click a process or click Details to inspect it"), detailsPage);
    m_detailSubtitle->setObjectName(QStringLiteral("mutedText"));
    detLayout->addWidget(m_detailTitle);
    detLayout->addWidget(m_detailSubtitle);

    auto *detGrid = new QGridLayout();
    detGrid->setSpacing(10);
    const QStringList detLabels = {
        tr("PID / Parent"), tr("User"), tr("State"), tr("Threads / Nice"),
        tr("CPU"), tr("Memory (RSS)"), tr("Disk Read / Write"), tr("Executable")
    };
    for (int i = 0; i < 8; ++i) {
        auto *card = new QFrame(detailsPage);
        card->setObjectName(QStringLiteral("cardFrame"));
        auto *vbox = new QVBoxLayout(card);
        vbox->setContentsMargins(12, 8, 12, 8);
        vbox->setSpacing(3);
        m_detailLabels[i] = new QLabel(detLabels[i], card);
        m_detailLabels[i]->setObjectName(QStringLiteral("mutedText"));
        m_detailFields[i] = new QLabel(QStringLiteral("—"), card);
        m_detailFields[i]->setObjectName(QStringLiteral("statValue"));
        m_detailFields[i]->setWordWrap(true);
        vbox->addWidget(m_detailLabels[i]);
        vbox->addWidget(m_detailFields[i]);
        detGrid->addWidget(card, i / 4, i % 4);
    }
    detLayout->addLayout(detGrid);

    m_detailCmdEdit = new QTextEdit(detailsPage);
    m_detailCmdEdit->setReadOnly(true);
    m_detailCmdEdit->setMaximumHeight(90);
    m_detailCmdEdit->setPlaceholderText(tr("Command line"));
    detLayout->addWidget(m_detailCmdEdit);

    auto *detActions = new QHBoxLayout();
    m_detSuspendBtn = new QPushButton(tr("Suspend / Resume"), detailsPage);
    m_detEffBtn = new QPushButton(tr("Toggle Efficiency"), detailsPage);
    m_detOpenDirBtn = new QPushButton(tr("Open folder"), detailsPage);
    m_detCopyCmdBtn = new QPushButton(tr("Copy command"), detailsPage);
    m_detEndBtn = new QPushButton(tr("End task"), detailsPage);
    m_detKillBtn = new QPushButton(tr("Force stop"), detailsPage);
    m_detEndBtn->setObjectName(QStringLiteral("tonalBtn"));
    m_detKillBtn->setObjectName(QStringLiteral("dangerBtn"));
    for (auto *b : {m_detSuspendBtn, m_detEffBtn, m_detOpenDirBtn, m_detCopyCmdBtn, m_detEndBtn, m_detKillBtn}) {
        b->setEnabled(false);
        detActions->addWidget(b);
    }
    detActions->addStretch(1);
    detLayout->addLayout(detActions);
    detLayout->addStretch(1);

    connect(m_detSuspendBtn, &QPushButton::clicked, this, [this] {
        const auto d = m_tasks->selectedProcessDetails();
        const qint64 pid = d.value(QStringLiteral("pid")).toLongLong();
        const QString st = d.value(QStringLiteral("state")).toString();
        if (pid > 0) m_tasks->setProcessSuspended(pid, st != QLatin1String("T") && st != QLatin1String("t"));
    });
    connect(m_detEffBtn, &QPushButton::clicked, this, [this] {
        const auto d = m_tasks->selectedProcessDetails();
        const qint64 pid = d.value(QStringLiteral("pid")).toLongLong();
        if (pid > 0) m_tasks->setProcessEfficiency(pid, !d.value(QStringLiteral("efficiency")).toBool());
    });
    connect(m_detOpenDirBtn, &QPushButton::clicked, this, [this] {
        if (m_tasks->selectedPid() > 0) m_tasks->openProcessLocation(m_tasks->selectedPid());
    });
    connect(m_detCopyCmdBtn, &QPushButton::clicked, this, [this] {
        if (m_tasks->selectedPid() > 0) m_tasks->copyProcessCommand(m_tasks->selectedPid());
    });
    connect(m_detEndBtn, &QPushButton::clicked, this, [this] { endSelectedProcess(false); });
    connect(m_detKillBtn, &QPushButton::clicked, this, [this] { endSelectedProcess(true); });

    m_stack->addWidget(detailsPage);
    setCentralWidget(central);

    // ── Shared Connections & Shortcuts ──────────────────────────────────────
    connect(m_refreshBtn, &QPushButton::clicked, this, [this] {
        const int idx = m_stack->currentIndex();
        if (idx == PageHealth) m_diagnostics->scanNow();
        else if (idx == PagePerformance) m_perf->refreshNow();
        else if (idx == PageStartup) m_tasks->refreshStartupApps();
        else if (idx == PageServices) m_tasks->refreshServices();
        else m_tasks->refreshNow();
    });
    connect(m_searchEdit, &QLineEdit::textChanged, m_processProxy, &ProcessFilterProxyModel::setSearchText);
    connect(m_processTable->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &SystemMonitorWindow::updateSelectedProcessBar);
    connect(m_endTaskBtn, &QPushButton::clicked, this, [this] { endSelectedProcess(false); });
    connect(m_forceStopBtn, &QPushButton::clicked, this, [this] { endSelectedProcess(true); });
    connect(m_resourceList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (auto *item = m_resourceList->item(row)) {
            m_selectedResourceKey = item->data(Qt::UserRole).toString();
            updatePerformance();
        }
    });

    new QShortcut(QKeySequence::Find, this, [this] {
        if (m_stack->currentIndex() == PageProcesses) m_searchEdit->setFocus();
        else if (m_stack->currentIndex() == PageStartup) m_startupSearch->setFocus();
        else if (m_stack->currentIndex() == PageServices) m_serviceSearch->setFocus();
    });
    new QShortcut(QKeySequence(QStringLiteral("Ctrl+W")), this, [this] { close(); });
    new QShortcut(QKeySequence(Qt::Key_F5), this, [this] { m_refreshBtn->click(); });
}

void SystemMonitorWindow::applyTheme()
{
    m_palette = buildPixelPalette();
    m_navBar->setPalette(m_palette);
    m_resourceDelegate->setPalette(m_palette);
    m_coreGrid->setPalette(m_palette);

    QString qss = QStringLiteral(R"(
        QMainWindow, QWidget { background-color: @bg@; color: @text@; font-family: "Roboto", "Inter", "Noto Sans CJK SC", "Noto Sans", sans-serif; font-size: 13px; }
        QLabel { background-color: transparent; }
        #headerTitle { font-family: "Comfortaa", "Inter Display", "Noto Sans", sans-serif; font-size: 20px; font-weight: 700; color: @text@; }
        #headerSubtitle, #mutedText { font-size: 12px; color: @muted@; }
        #sectionTitle { font-family: "Comfortaa", "Inter Display", "Noto Sans", sans-serif; font-size: 18px; font-weight: 700; color: @text@; }
        #heroMetric { font-family: "Comfortaa", "Inter Display", "Noto Sans", sans-serif; font-size: 24px; font-weight: 700; color: @primary@; }
        #statValue { font-size: 14px; font-weight: 600; color: @text@; }
        #cardFrame { background-color: @surface@; border: 1px solid transparent; border-radius: 20px; }
        #heroCard { background-color: @shigh@; border: 1px solid transparent; border-radius: 28px; }
        #metricTile { background-color: @surface@; border: 1px solid transparent; border-radius: 20px; }
        #bannerFrame { background-color: @pcontainer@; border: 1px solid transparent; border-radius: 16px; }
        #statusBadge { background-color: @pcontainer@; color: @onpcontainer@; border-radius: 12px; padding: 4px 12px; font-weight: 700; font-size: 12px; }
        QPushButton { background-color: @shigh@; color: @text@; border: 1px solid transparent; border-radius: 16px; min-height: 20px; padding: 6px 16px; font-weight: 500; }
        QPushButton:hover { background-color: @shighest@; }
        QPushButton:disabled { color: @muted@; background-color: @surface@; }
        QPushButton#filterChip { background-color: @shigh@; border: 1px solid transparent; border-radius: 16px; min-height: 20px; padding: 6px 14px; }
        QPushButton#filterChip:checked { background-color: @pcontainer@; color: @onpcontainer@; font-weight: 600; }
        QPushButton#filledBtn { background-color: @primary@; color: @onprimary@; border: 1px solid transparent; border-radius: 16px; min-height: 22px; padding: 6px 18px; font-weight: 600; }
        QPushButton#filledBtn:hover { background-color: @pcontainer@; color: @onpcontainer@; }
        QPushButton#tonalBtn { background-color: @pcontainer@; color: @onpcontainer@; border: 1px solid transparent; border-radius: 16px; min-height: 20px; padding: 6px 16px; }
        QPushButton#tonalBtn:hover { background-color: @shighest@; }
        QPushButton#tonalBtn:disabled { background-color: @shigh@; color: @muted@; }
        QPushButton#splitLeftBtn { background-color: @pcontainer@; color: @onpcontainer@; border: 1px solid transparent; border-top-left-radius: 16px; border-bottom-left-radius: 16px; border-top-right-radius: 6px; border-bottom-right-radius: 6px; min-height: 20px; padding: 6px 14px; font-weight: 600; }
        QPushButton#splitLeftBtn:hover { background-color: @shighest@; }
        QPushButton#splitRightBtn { background-color: @pcontainer@; color: @onpcontainer@; border: 1px solid transparent; border-top-left-radius: 6px; border-bottom-left-radius: 6px; border-top-right-radius: 16px; border-bottom-right-radius: 16px; min-height: 20px; padding: 6px 8px; font-weight: 600; }
        QPushButton#splitRightBtn:hover { background-color: @shighest@; }
        QPushButton#dangerBtn { color: @danger@; background-color: @dcontainer@; border: 1px solid transparent; border-radius: 16px; min-height: 20px; padding: 6px 16px; }
        QPushButton#dangerBtn:hover { background-color: @danger@; color: @bg@; }
        QLineEdit, QComboBox, QTextEdit { background-color: @shigh@; color: @text@; border: 1px solid transparent; border-radius: 16px; min-height: 20px; padding: 6px 14px; }
        QComboBox::drop-down { border: none; width: 22px; }
        QLineEdit:focus, QTextEdit:focus { background-color: @shighest@; }
        QMenu { background-color: @shigh@; color: @text@; border: 1px solid transparent; border-radius: 16px; padding: 6px; }
        QMenu::item { padding: 8px 14px; border-radius: 10px; }
        QMenu::item:selected { background-color: @pcontainer@; color: @onpcontainer@; }
        QMenu::separator { height: 1px; background: @outline@; margin: 4px 10px; }
        QTableView { background-color: @surface@; alternate-background-color: @shigh@; border: 1px solid transparent; border-radius: 20px; selection-background-color: @pcontainer@; selection-color: @onpcontainer@; outline: none; }
        QHeaderView::section { background-color: @shigh@; color: @muted@; border: none; padding: 9px 12px; font-weight: 600; }
        QListWidget { background-color: transparent; border: none; outline: none; }
        QScrollArea { background-color: transparent; border: none; }
        QScrollBar:vertical { background: transparent; width: 8px; margin: 4px 0; }
        QScrollBar::handle:vertical { background: @outline@; border-radius: 4px; min-height: 28px; }
        QScrollBar::handle:vertical:hover { background: @muted@; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical, QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { height: 0px; background: transparent; }
    )");
    qss.replace(QStringLiteral("@bg@"), m_palette.bg.name());
    qss.replace(QStringLiteral("@surface@"), m_palette.surface.name());
    qss.replace(QStringLiteral("@shigh@"), m_palette.surfaceHigh.name());
    qss.replace(QStringLiteral("@shighest@"), m_palette.surfaceHighest.name());
    qss.replace(QStringLiteral("@text@"), m_palette.text.name());
    qss.replace(QStringLiteral("@muted@"), m_palette.muted.name());
    qss.replace(QStringLiteral("@primary@"), m_palette.primary.name());
    qss.replace(QStringLiteral("@onprimary@"), m_palette.onPrimary.name());
    qss.replace(QStringLiteral("@pcontainer@"), m_palette.primaryContainer.name());
    qss.replace(QStringLiteral("@onpcontainer@"), m_palette.onPrimaryContainer.name());
    qss.replace(QStringLiteral("@outline@"), m_palette.outlineVariant.name());
    qss.replace(QStringLiteral("@danger@"), m_palette.danger.name());
    qss.replace(QStringLiteral("@dcontainer@"), m_palette.dangerContainer.name());
    setStyleSheet(qss);

    if (m_perfMainGraph) {
        m_perfMainGraph->setColors(
            m_palette.primary,
            m_palette.secondary,
            m_palette.outlineVariant);
    }
}

void SystemMonitorWindow::switchToPage(const QString &pageName)
{
    int idx = PageHealth;
    const QString low = pageName.toLower();
    if (low == QLatin1String("processes")) idx = PageProcesses;
    else if (low == QLatin1String("performance")) idx = PagePerformance;
    else if (low == QLatin1String("startup")) idx = PageStartup;
    else if (low == QLatin1String("services")) idx = PageServices;
    else if (low == QLatin1String("users")) idx = PageUsers;
    else if (low == QLatin1String("details")) idx = PageDetails;

    m_stack->setCurrentIndex(idx);
    m_navBar->setCurrentIndex(idx, isVisible());
    syncSubscriptions();
    updateHeader();

    if (idx == PageHealth) updateHealth();
    else if (idx == PageProcesses) updateProcesses();
    else if (idx == PagePerformance) updatePerformance();
    else if (idx == PageStartup) updateStartup();
    else if (idx == PageServices) updateServices();
    else if (idx == PageUsers) updateUsers();
    else if (idx == PageDetails) updateProcessDetails();
}

void SystemMonitorWindow::syncSubscriptions()
{
    m_perf->unsubscribe(QStringLiteral("native-perf"));
    m_tasks->unsubscribe(QStringLiteral("native-tasks"));

    const bool visibleAndActive = isVisible() && !isMinimized();
    const int idx = m_stack->currentIndex();
    m_diagnostics->setActive(visibleAndActive && (idx == PageHealth || idx == PageServices));

    if (!visibleAndActive)
        return;

    switch (idx) {
    case PageHealth:
        // DiagnosticsController owns subscriptions for Health.
        break;
    case PageProcesses:
        m_tasks->subscribe(QStringLiteral("native-tasks"), {QStringLiteral("processes")});
        break;
    case PagePerformance:
        m_perf->subscribe(QStringLiteral("native-perf"), {
            QStringLiteral("cpu"), QStringLiteral("memory"), QStringLiteral("network"),
            QStringLiteral("disk"), QStringLiteral("gpu"), QStringLiteral("system")
        });
        break;
    case PageStartup:
        m_tasks->subscribe(QStringLiteral("native-tasks"), {QStringLiteral("startup")});
        break;
    case PageServices:
        m_tasks->subscribe(QStringLiteral("native-tasks"), {QStringLiteral("services")});
        break;
    case PageUsers:
        m_tasks->subscribe(QStringLiteral("native-tasks"), {QStringLiteral("users")});
        break;
    case PageDetails:
        m_tasks->subscribe(QStringLiteral("native-tasks"), {QStringLiteral("details")});
        break;
    default:
        break;
    }
}

void SystemMonitorWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange)
        syncSubscriptions();
}

void SystemMonitorWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
    syncSubscriptions();
}

void SystemMonitorWindow::hideEvent(QHideEvent *event)
{
    QMainWindow::hideEvent(event);
    syncSubscriptions();
}

void SystemMonitorWindow::setCategory(const QString &category)
{
    for (QPushButton *btn : m_categoryButtons)
        btn->setChecked(btn->property("categoryId").toString() == category);
    m_processProxy->setCategoryFilter(category);
}

void SystemMonitorWindow::refreshPowerProfiles()
{
    QDBusInterface iface(QStringLiteral("org.freedesktop.UPower.PowerProfiles"),
                         QStringLiteral("/org/freedesktop/UPower/PowerProfiles"),
                         QStringLiteral("org.freedesktop.UPower.PowerProfiles"),
                         QDBusConnection::systemBus());
    m_activePowerProfile = iface.isValid() ? iface.property("ActiveProfile").toString() : QString();
    for (QLabel *lbl : findChildren<QLabel *>()) {
        if (lbl->property("powerLabel").toBool())
            lbl->setVisible(iface.isValid());
    }
    for (QPushButton *btn : m_powerProfileBtns) {
        const QString id = btn->property("profileId").toString();
        btn->setVisible(iface.isValid());
        btn->setChecked(id == m_activePowerProfile);
    }
}

void SystemMonitorWindow::setPowerProfile(const QString &profile)
{
    QDBusInterface props(QStringLiteral("org.freedesktop.UPower.PowerProfiles"),
                         QStringLiteral("/org/freedesktop/UPower/PowerProfiles"),
                         QStringLiteral("org.freedesktop.DBus.Properties"),
                         QDBusConnection::systemBus());
    props.asyncCall(QStringLiteral("Set"),
                    QStringLiteral("org.freedesktop.UPower.PowerProfiles"),
                    QStringLiteral("ActiveProfile"),
                    QVariant::fromValue(QDBusVariant(profile)));
    m_activePowerProfile = profile;
    for (QPushButton *btn : m_powerProfileBtns)
        btn->setChecked(btn->property("profileId").toString() == profile);
}

void SystemMonitorWindow::updateHeader()
{
    const bool paused = m_perf->paused() || m_tasks->paused();
    QString base;
    switch (m_stack->currentIndex()) {
    case PageHealth: {
        const auto snap = m_diagnostics->snapshot();
        base = tr("System Health: %1").arg(snap.statusText);
        break;
    }
    case PageProcesses:
        base = tr("%1 processes").arg(m_tasks->processes().size());
        break;
    case PagePerformance:
        base = tr("CPU %1% · Memory %2 / %3")
                   .arg(std::round(m_perf->cpuUsage()))
                   .arg(formatBytes(static_cast<double>(m_perf->memoryUsedBytes())),
                        formatBytes(static_cast<double>(m_perf->memoryTotalBytes())));
        break;
    case PageStartup:
        base = tr("%1 startup entries").arg(m_tasks->startupApps().size());
        break;
    case PageServices:
        base = tr("%1 services").arg(m_tasks->services().size());
        break;
    case PageUsers:
        base = tr("%1 active users").arg(m_tasks->userSummaries().size());
        break;
    case PageDetails: {
        const auto d = m_tasks->selectedProcessDetails();
        base = d.value(QStringLiteral("pid")).toLongLong() > 0
            ? tr("PID %1").arg(d.value(QStringLiteral("pid")).toLongLong())
            : tr("Select a process to inspect");
        break;
    }
    }
    m_subtitleLabel->setText(paused ? tr("%1 · Paused").arg(base) : base);
}

void SystemMonitorWindow::updateHealth()
{
    if (m_stack->currentIndex() != PageHealth)
        return;

    const auto snap = m_diagnostics->snapshot();
    m_healthStatusBadge->setText(snap.statusText);
    m_healthHeadlineLabel->setText(snap.headline);
    m_healthSummaryLabel->setText(snap.summary);
    m_healthScanTimeLabel->setText(snap.lastScan.isValid()
        ? tr("Last scan: %1").arg(snap.lastScan.toString(QStringLiteral("HH:mm:ss")))
        : tr("Last scan: —"));
    m_healthCriticalCountLabel->setText(QString::number(snap.criticalCount));
    m_healthWarningCountLabel->setText(QString::number(snap.warningCount));
    m_healthInfoCountLabel->setText(QString::number(snap.infoCount));

    auto applyBadgeColor = [this](QLabel *badge, MeoDiagnostics::HealthStatus st) {
        QColor bg = m_palette.primaryContainer;
        QColor fg = m_palette.onPrimaryContainer;
        if (st == MeoDiagnostics::HealthStatus::Critical) {
            bg = m_palette.dangerContainer;
            fg = m_palette.danger;
        } else if (st == MeoDiagnostics::HealthStatus::Warning) {
            bg = m_palette.secondaryContainer;
            fg = m_palette.tertiary;
        } else if (st == MeoDiagnostics::HealthStatus::Unavailable
                   || st == MeoDiagnostics::HealthStatus::Scanning) {
            bg = m_palette.surfaceHigh;
            fg = m_palette.muted;
        }
        badge->setStyleSheet(QStringLiteral("background-color: %1; color: %2; border-radius: 10px; padding: 3px 10px; font-weight: 700; font-size: 12px;")
                                 .arg(bg.name(), fg.name()));
    };
    applyBadgeColor(m_healthStatusBadge, snap.status);

    const MeoDiagnostics::HealthMetricSummary cards[6] = {
        snap.cpuSummary,
        snap.memorySummary,
        snap.servicesSummary,
        snap.psiSummary,
        snap.gpuSummary,
        snap.storageSummary,
    };
    for (int i = 0; i < 6; ++i) {
        m_healthCards[i].value->setText(cards[i].valueText);
        m_healthCards[i].status->setText(cards[i].statusText);
        m_healthCards[i].detail->setText(cards[i].detailText);
    }

    // Rebuild issues list
    while (QLayoutItem *item = m_healthIssuesLayout->takeAt(0)) {
        if (QWidget *w = item->widget())
            w->deleteLater();
        delete item;
    }

    if (snap.issues.isEmpty()) {
        auto *emptyCard = new QFrame(m_healthIssuesContainer);
        emptyCard->setObjectName(QStringLiteral("cardFrame"));
        auto *vbox = new QVBoxLayout(emptyCard);
        vbox->setContentsMargins(16, 14, 16, 14);
        auto *lbl = new QLabel(
            snap.status == MeoDiagnostics::HealthStatus::Scanning
                ? tr("Scanning system metrics and services…")
                : (snap.status == MeoDiagnostics::HealthStatus::Unavailable
                    ? tr("System telemetry is unavailable in this environment.")
                    : tr("No issues detected. All monitored subsystems are within normal thresholds.")),
            emptyCard);
        lbl->setObjectName(QStringLiteral("mutedText"));
        lbl->setWordWrap(true);
        vbox->addWidget(lbl);
        m_healthIssuesLayout->addWidget(emptyCard);
    } else {
        for (int idx = 0; idx < snap.issues.size(); ++idx) {
            const auto &issue = snap.issues.at(idx);
            auto *card = new QFrame(m_healthIssuesContainer);
            const bool isFirst = (idx == 0);
            const bool isLast = (idx == snap.issues.size() - 1);
            const int rTop = isFirst ? 24 : 6;
            const int rBot = isLast ? 24 : 6;
            card->setStyleSheet(QStringLiteral(
                "QFrame { background-color: %1; border: none; "
                "border-top-left-radius: %2px; border-top-right-radius: %2px; "
                "border-bottom-left-radius: %3px; border-bottom-right-radius: %3px; }")
                .arg(m_palette.surface.name())
                .arg(rTop)
                .arg(rBot));
            auto *vbox = new QVBoxLayout(card);
            vbox->setContentsMargins(18, 14, 18, 14);
            vbox->setSpacing(6);

            auto *top = new QHBoxLayout();
            top->setSpacing(8);
            const QString sevText = issue.severity == MeoDiagnostics::DiagnosticSeverity::Critical
                ? tr("Critical")
                : (issue.severity == MeoDiagnostics::DiagnosticSeverity::Warning ? tr("Warning") : tr("Info"));
            const QString evText = issue.evidenceLevel == MeoDiagnostics::EvidenceLevel::Confirmed
                ? tr("Confirmed")
                : (issue.evidenceLevel == MeoDiagnostics::EvidenceLevel::Suspected ? tr("Suspected") : tr("Unavailable"));

            auto *sevLabel = new QLabel(QStringLiteral("%1 · %2").arg(sevText, evText), card);
            sevLabel->setObjectName(QStringLiteral("mutedText"));
            auto *titleLabel = new QLabel(issue.title, card);
            titleLabel->setObjectName(QStringLiteral("statValue"));
            top->addWidget(titleLabel, 1);
            top->addWidget(sevLabel);
            vbox->addLayout(top);

            auto *whatLbl = new QLabel(tr("What happened: %1").arg(issue.whatHappened), card);
            whatLbl->setWordWrap(true);
            auto *whyLbl = new QLabel(tr("Why it matters: %1").arg(issue.whyItMatters), card);
            whyLbl->setObjectName(QStringLiteral("mutedText"));
            whyLbl->setWordWrap(true);
            auto *doLbl = new QLabel(tr("What you can do: %1").arg(issue.whatToDo), card);
            doLbl->setWordWrap(true);
            vbox->addWidget(whatLbl);
            vbox->addWidget(whyLbl);
            vbox->addWidget(doLbl);

            if (!issue.targetPage.isEmpty()) {
                auto *btnRow = new QHBoxLayout();
                btnRow->addStretch(1);
                const QString btnLabel = (issue.targetPage == QLatin1String("drkonqi"))
                    ? tr("Open Crash Viewer →")
                    : tr("Review in %1 →").arg(issue.targetPage.left(1).toUpper() + issue.targetPage.mid(1));
                auto *navBtn = new QPushButton(btnLabel, card);
                navBtn->setObjectName(QStringLiteral("tonalBtn"));
                connect(navBtn, &QPushButton::clicked, this, [this, issue] {
                    if (issue.targetPage == QLatin1String("drkonqi")) {
                        const QString bin = QStandardPaths::findExecutable(QStringLiteral("drkonqi-coredump-gui"));
                        if (!bin.isEmpty()) {
                            QProcess::startDetached(bin, {});
                        } else {
                            QMessageBox::information(this, tr("Crash Viewer"),
                                tr("drkonqi-coredump-gui is not installed. Install the drkonqi package to inspect crash reports."));
                        }
                        return;
                    }
                    switchToPage(issue.targetPage);
                    if (issue.targetPage == QLatin1String("services") && !issue.targetUnit.isEmpty()) {
                        m_tasks->selectService(issue.targetUnit, issue.targetScope);
                        m_serviceSearch->setText(issue.targetUnit);
                        if (m_serviceProxy->rowCount() > 0)
                            m_serviceTable->selectRow(0);
                    }
                });
                btnRow->addWidget(navBtn);
                vbox->addLayout(btnRow);
            }
            m_healthIssuesLayout->addWidget(card);
        }
    }
    updateHeader();
}

void SystemMonitorWindow::updateProcesses()
{
    if (m_stack->currentIndex() != PageProcesses)
        return;
    const QVariantList source = m_treeMode ? m_tasks->processTree()
                              : (m_groupMode ? m_tasks->processGroups() : m_tasks->processes());
    m_processModel->setProcesses(source, m_groupMode && !m_treeMode, m_treeMode);
    if (m_selectedPid > 0) {
        for (int r = 0; r < m_processProxy->rowCount(); ++r) {
            const QModelIndex srcIdx = m_processProxy->mapToSource(m_processProxy->index(r, 0));
            if (m_processModel->processAt(srcIdx.row()).value(QStringLiteral("pid")).toLongLong() == m_selectedPid) {
                m_processTable->selectRow(r);
                break;
            }
        }
    }
    updateHeader();
    updateSelectedProcessBar();
}

void SystemMonitorWindow::updateSelectedProcessBar()
{
    const auto selected = m_processTable->selectionModel()->selectedRows();
    if (selected.isEmpty()) {
        m_selectedPid = -1;
        m_selectedInfoLabel->setText(tr("Select a process to manage"));
        for (auto *b : {m_detailsBtn, m_efficiencyBtn, m_prioHighBtn, m_prioNormalBtn, m_prioLowBtn, m_endTaskBtn, m_forceStopBtn})
            b->setEnabled(false);
        return;
    }
    const QModelIndex srcIdx = m_processProxy->mapToSource(selected.first());
    const QVariantMap proc = m_processModel->processAt(srcIdx.row());
    m_selectedPid = proc.value(QStringLiteral("pid")).toLongLong();
    const QString name = proc.value(QStringLiteral("appName")).toString().isEmpty()
        ? proc.value(QStringLiteral("name")).toString()
        : proc.value(QStringLiteral("appName")).toString();
    const bool canControl = proc.value(QStringLiteral("canControl")).toBool();
    const bool grouped = m_groupMode && !m_treeMode;

    m_selectedInfoLabel->setText(grouped
        ? tr("%1 · %2 processes (double-click to inspect)").arg(name).arg(proc.value(QStringLiteral("processCount")).toInt())
        : tr("%1 (PID %2) · %3 threads").arg(name).arg(m_selectedPid).arg(proc.value(QStringLiteral("threads")).toInt()));

    m_detailsBtn->setEnabled(!grouped && m_selectedPid > 0);
    m_efficiencyBtn->setEnabled(!grouped && canControl);
    m_efficiencyBtn->setChecked(proc.value(QStringLiteral("efficiency")).toBool());
    for (auto *b : {m_prioHighBtn, m_prioNormalBtn, m_prioLowBtn})
        b->setEnabled(!grouped && canControl);
    m_endTaskBtn->setEnabled(canControl);
    m_forceStopBtn->setEnabled(canControl);
}

void SystemMonitorWindow::endSelectedProcess(bool force)
{
    if (m_selectedPid <= 0)
        return;
    const auto answer = QMessageBox::question(
        this,
        force ? tr("Force stop?") : tr("End task?"),
        force ? tr("PID %1 will be stopped immediately. Unsaved work may be lost.").arg(m_selectedPid)
              : tr("PID %1 will be asked to exit.").arg(m_selectedPid));
    if (answer == QMessageBox::Yes)
        m_tasks->terminateProcess(m_selectedPid, force);
}

void SystemMonitorWindow::updatePerformance()
{
    if (m_stack->currentIndex() != PagePerformance)
        return;
    updateHeader();

    struct Entry {
        QString key;
        QString title;
        QString sub;
        QVariantList history;
        double maxVal;
        QColor color;
    };
    QList<Entry> entries;
    entries.append({QStringLiteral("cpu"), QStringLiteral("CPU"),
                    QStringLiteral("%1%").arg(std::round(m_perf->cpuUsage())),
                    m_perf->cpuHistory(), 100.0, m_palette.primary});
    entries.append({QStringLiteral("memory"), tr("Memory"),
                    QStringLiteral("%1 / %2").arg(formatBytes(static_cast<double>(m_perf->memoryUsedBytes())),
                                                  formatBytes(static_cast<double>(m_perf->memoryTotalBytes()))),
                    m_perf->memoryHistory(), 100.0, m_palette.secondary});

    const QVariantList disks = m_perf->disks();
    for (int i = 0; i < disks.size(); ++i) {
        const QVariantMap d = disks[i].toMap();
        entries.append({QStringLiteral("disk:%1").arg(d.value(QStringLiteral("name")).toString()),
                        tr("Disk (%1)").arg(d.value(QStringLiteral("name")).toString()),
                        QStringLiteral("%1%").arg(std::round(d.value(QStringLiteral("usage")).toDouble())),
                        d.value(QStringLiteral("readHistory")).toList(), 0.0, m_palette.tertiary});
    }
    const QVariantList nets = m_perf->networkInterfaces();
    for (int i = 0; i < nets.size(); ++i) {
        const QVariantMap n = nets[i].toMap();
        entries.append({QStringLiteral("net:%1").arg(n.value(QStringLiteral("name")).toString()),
                        n.value(QStringLiteral("name")).toString(),
                        n.value(QStringLiteral("up")).toBool()
                            ? formatBits(n.value(QStringLiteral("rxBytesPerSecond")).toDouble()) : tr("Down"),
                        n.value(QStringLiteral("rxHistory")).toList(), 0.0, m_palette.primary});
    }
    const QVariantList gpus = m_perf->gpus();
    for (int i = 0; i < gpus.size(); ++i) {
        const QVariantMap g = gpus[i].toMap();
        const double gpuUsage = g.value(QStringLiteral("usage")).toDouble();
        entries.append({QStringLiteral("gpu:%1").arg(i),
                        tr("GPU %1").arg(i),
                        gpuUsage >= 0.0 ? QStringLiteral("%1%").arg(std::round(gpuUsage)) : QStringLiteral("—"),
                        g.value(QStringLiteral("history")).toList(), 100.0, m_palette.tertiary});
    }

    m_resourceList->blockSignals(true);
    if (m_resourceList->count() != entries.size())
        m_resourceList->clear();
    for (int i = 0; i < entries.size(); ++i) {
        QListWidgetItem *item = i < m_resourceList->count()
            ? m_resourceList->item(i) : new QListWidgetItem(m_resourceList);
        item->setText(entries[i].title);
        item->setData(Qt::UserRole, entries[i].key);
        item->setData(Qt::UserRole + 1, entries[i].sub);
        item->setData(Qt::UserRole + 2, entries[i].history);
        item->setData(Qt::UserRole + 3, entries[i].maxVal);
        item->setData(Qt::UserRole + 4, entries[i].color);
        if (entries[i].key == m_selectedResourceKey)
            m_resourceList->setCurrentRow(i);
    }
    m_resourceList->blockSignals(false);

    const bool isCpu = (m_selectedResourceKey == QLatin1String("cpu"));
    m_cpuOverallBtn->setVisible(isCpu);
    m_cpuCoresBtn->setVisible(isCpu);
    m_perfMainGraph->setVisible(!isCpu || !m_cpuShowCores);
    m_coreGrid->setVisible(isCpu && m_cpuShowCores);

    auto setStat = [&](int i, const QString &label, const QString &value) {
        m_perfStatsLabels[i]->setText(label);
        m_perfStatsGrid[i]->setText(value);
    };

    if (m_selectedResourceKey == QLatin1String("memory")) {
        m_perfDetailTitle->setText(tr("Memory"));
        m_perfDetailSubtitle->setText(formatBytes(static_cast<double>(m_perf->memoryTotalBytes())) + tr(" total"));
        m_perfPrimaryMetric->setText(QStringLiteral("%1%").arg(std::round(m_perf->memoryUsage())));
        m_perfSecondaryMetric->setText(formatBytes(static_cast<double>(m_perf->memoryUsedBytes())) + tr(" in use"));
        m_perfGraphCaption->setText(tr("Memory usage (%)"));
        m_perfMainGraph->setSeries(toDoubleVector(m_perf->memoryHistory()), {}, 100.0);
        setStat(0, tr("In use"), formatBytes(static_cast<double>(m_perf->memoryUsedBytes())));
        setStat(1, tr("Available"), formatBytes(static_cast<double>(m_perf->memoryAvailableBytes())));
        setStat(2, tr("Cached"), formatBytes(static_cast<double>(m_perf->memoryCachedBytes())));
        setStat(3, tr("Buffers"), formatBytes(static_cast<double>(m_perf->memoryBuffersBytes())));
        setStat(4, tr("Swap"), QStringLiteral("%1 / %2").arg(
            formatBytes(static_cast<double>(m_perf->swapUsedBytes())),
            formatBytes(static_cast<double>(m_perf->swapTotalBytes()))));
        setStat(5, tr("ZRAM"), m_perf->zramDiskSizeBytes() > 0
            ? QStringLiteral("%1 (%2x)").arg(formatBytes(static_cast<double>(m_perf->zramMemoryUsedBytes())))
                                        .arg(m_perf->zramCompressionRatio(), 0, 'f', 1)
            : tr("Inactive"));
        return;
    }

    if (m_selectedResourceKey.startsWith(QLatin1String("disk:"))) {
        const QString diskName = m_selectedResourceKey.mid(5);
        QVariantMap target;
        for (const QVariant &v : disks) {
            if (v.toMap().value(QStringLiteral("name")).toString() == diskName) { target = v.toMap(); break; }
        }
        m_perfDetailTitle->setText(tr("Disk (%1)").arg(diskName));
        m_perfDetailSubtitle->setText(target.value(QStringLiteral("model")).toString());
        m_perfPrimaryMetric->setText(QStringLiteral("%1%").arg(std::round(target.value(QStringLiteral("usage")).toDouble())));
        m_perfSecondaryMetric->setText(target.value(QStringLiteral("type")).toString());
        m_perfGraphCaption->setText(tr("Read (primary) & Write (secondary) throughput"));
        m_perfMainGraph->setSeries(
            toDoubleVector(target.value(QStringLiteral("readHistory")).toList()),
            toDoubleVector(target.value(QStringLiteral("writeHistory")).toList()), 0.0);
        setStat(0, tr("Read speed"), formatRate(target.value(QStringLiteral("readBytesPerSecond")).toDouble()));
        setStat(1, tr("Write speed"), formatRate(target.value(QStringLiteral("writeBytesPerSecond")).toDouble()));
        setStat(2, tr("Active time"), QStringLiteral("%1%").arg(std::round(target.value(QStringLiteral("usage")).toDouble())));
        setStat(3, tr("Capacity"), formatBytes(target.value(QStringLiteral("sizeBytes")).toDouble()));
        setStat(4, tr("Storage used"), formatBytes(static_cast<double>(m_perf->storageUsedBytes())));
        setStat(5, tr("Storage total"), formatBytes(static_cast<double>(m_perf->storageTotalBytes())));
        return;
    }

    if (m_selectedResourceKey.startsWith(QLatin1String("net:"))) {
        const QString iface = m_selectedResourceKey.mid(4);
        QVariantMap target;
        for (const QVariant &v : nets) {
            if (v.toMap().value(QStringLiteral("name")).toString() == iface) { target = v.toMap(); break; }
        }
        m_perfDetailTitle->setText(tr("Network (%1)").arg(iface));
        m_perfDetailSubtitle->setText(target.value(QStringLiteral("up")).toBool() ? tr("Connected") : tr("Not connected"));
        m_perfPrimaryMetric->setText(formatBits(target.value(QStringLiteral("rxBytesPerSecond")).toDouble()));
        m_perfSecondaryMetric->setText(tr("Send %1").arg(formatBits(target.value(QStringLiteral("txBytesPerSecond")).toDouble())));
        m_perfGraphCaption->setText(tr("Receive (primary) & Send (secondary)"));
        m_perfMainGraph->setSeries(
            toDoubleVector(target.value(QStringLiteral("rxHistory")).toList()),
            toDoubleVector(target.value(QStringLiteral("txHistory")).toList()), 0.0);
        setStat(0, tr("Receive"), formatRate(target.value(QStringLiteral("rxBytesPerSecond")).toDouble()));
        setStat(1, tr("Send"), formatRate(target.value(QStringLiteral("txBytesPerSecond")).toDouble()));
        setStat(2, tr("Type"), target.value(QStringLiteral("kind")).toString());
        setStat(3, tr("Total received"), formatBytes(target.value(QStringLiteral("rxTotalBytes")).toDouble()));
        setStat(4, tr("Total sent"), formatBytes(target.value(QStringLiteral("txTotalBytes")).toDouble()));
        setStat(5, tr("Link"), target.value(QStringLiteral("up")).toBool() ? tr("Up") : tr("Down"));
        return;
    }

    if (m_selectedResourceKey.startsWith(QLatin1String("gpu:"))) {
        const int gpuIdx = m_selectedResourceKey.mid(4).toInt();
        const QVariantMap target = (gpuIdx >= 0 && gpuIdx < gpus.size()) ? gpus[gpuIdx].toMap() : QVariantMap{};
        m_perfDetailTitle->setText(tr("GPU %1").arg(gpuIdx));
        m_perfDetailSubtitle->setText(target.value(QStringLiteral("name")).toString());
        const double gpuUsage = target.value(QStringLiteral("usage")).toDouble();
        m_perfPrimaryMetric->setText(gpuUsage >= 0.0 ? QStringLiteral("%1%").arg(std::round(gpuUsage)) : QStringLiteral("—"));
        const double temp = target.value(QStringLiteral("temperature")).toDouble();
        m_perfSecondaryMetric->setText(temp > 0 ? QStringLiteral("%1 °C").arg(std::round(temp)) : QString());
        m_perfGraphCaption->setText(tr("GPU utilization (%)"));
        m_perfMainGraph->setSeries(toDoubleVector(target.value(QStringLiteral("history")).toList()), {}, 100.0);
        setStat(0, tr("Utilization"), gpuUsage >= 0.0 ? QStringLiteral("%1%").arg(std::round(gpuUsage)) : QStringLiteral("—"));
        setStat(1, tr("Temperature"), temp > 0 ? QStringLiteral("%1 °C").arg(std::round(temp)) : QStringLiteral("—"));
        setStat(2, tr("VRAM used"), formatBytes(target.value(QStringLiteral("memoryUsedBytes")).toDouble()));
        setStat(3, tr("VRAM total"), formatBytes(target.value(QStringLiteral("memoryTotalBytes")).toDouble()));
        setStat(4, tr("Driver"), target.value(QStringLiteral("driver")).toString());
        setStat(5, tr("Vendor"), target.value(QStringLiteral("vendor")).toString());
        return;
    }

    m_perfDetailTitle->setText(QStringLiteral("CPU"));
    m_perfDetailSubtitle->setText(m_perf->cpuModel());
    m_perfPrimaryMetric->setText(QStringLiteral("%1%").arg(std::round(m_perf->cpuUsage())));
    const double freq = m_perf->cpuFrequencyMHz();
    m_perfSecondaryMetric->setText(freq >= 1000.0
        ? QStringLiteral("%1 GHz").arg(freq / 1000.0, 0, 'f', 2)
        : (freq > 0.0 ? QStringLiteral("%1 MHz").arg(std::round(freq)) : QStringLiteral("—")));
    m_perfGraphCaption->setText(m_cpuShowCores ? tr("Logical processors") : tr("CPU utilization (%)"));
    if (m_cpuShowCores)
        m_coreGrid->setCores(m_perf->cpuCores());
    else
        m_perfMainGraph->setSeries(toDoubleVector(m_perf->cpuHistory()), {}, 100.0);
    setStat(0, tr("Cores / Threads"), QStringLiteral("%1 / %2").arg(m_perf->physicalCores()).arg(m_perf->logicalCores()));
    setStat(1, tr("Temperature"), m_perf->cpuTemperature() > 0
        ? QStringLiteral("%1 °C").arg(std::round(m_perf->cpuTemperature())) : QStringLiteral("—"));
    setStat(2, tr("Load average"), QStringLiteral("%1, %2, %3")
        .arg(m_perf->loadAverage1(), 0, 'f', 2)
        .arg(m_perf->loadAverage5(), 0, 'f', 2)
        .arg(m_perf->loadAverage15(), 0, 'f', 2));
    setStat(3, tr("Processes"), QString::number(m_perf->processCount()));
    setStat(4, tr("Uptime"), formatUptime(m_perf->uptimeSeconds()));
    setStat(5, tr("Architecture"), m_perf->cpuArchitecture());
}

void SystemMonitorWindow::updateStartup()
{
    if (m_stack->currentIndex() != PageStartup)
        return;
    const QVariantList apps = m_tasks->startupApps();
    QList<QStringList> rows;
    rows.reserve(apps.size());
    for (const QVariant &v : apps) {
        const QVariantMap m = v.toMap();
        rows.append({
            m.value(QStringLiteral("name")).toString(),
            m.value(QStringLiteral("enabled")).toBool() ? tr("Enabled") : tr("Disabled"),
            m.value(QStringLiteral("exec")).toString()
        });
    }
    m_startupModel->setRows(rows, apps);
    updateHeader();
}

void SystemMonitorWindow::setServiceFilter(const QString &filter)
{
    for (QPushButton *btn : m_serviceFilterButtons)
        btn->setChecked(btn->property("serviceFilterId").toString() == filter);
    m_serviceProxy->setScopeFilter(filter);
}

void SystemMonitorWindow::updateServiceActionBar()
{
    const auto sel = m_serviceTable->selectionModel()->selectedRows();
    if (sel.isEmpty()) {
        m_svcStartBtn->setEnabled(false);
        m_svcStopBtn->setEnabled(false);
        m_svcRestartBtn->setEnabled(false);
        m_svcDetailLabel->setText(tr("Select a service to inspect or manage"));
        m_svcAuditLabel->setText(tr("User services can be controlled here; system services are read-only without administrator privileges."));
        return;
    }

    const auto raw = m_serviceModel->rawAt(m_serviceProxy->mapToSource(sel.first()).row());
    const QString unit = raw.value(QStringLiteral("unit")).toString();
    const QString scope = raw.value(QStringLiteral("scope")).toString();
    const QString activeState = raw.value(QStringLiteral("activeState")).toString();
    const bool actionable = raw.value(QStringLiteral("actionable")).toBool();
    const QString scopeLabel = (scope == QLatin1String("system")) ? tr("System Service") : tr("User Service");

    m_svcStartBtn->setEnabled(actionable && activeState != QLatin1String("active"));
    m_svcStopBtn->setEnabled(actionable && activeState == QLatin1String("active"));
    m_svcRestartBtn->setEnabled(actionable);

    const auto details = m_tasks->selectedServiceDetails();
    const bool hasSelectedDetails = details.value(QStringLiteral("unit")).toString() == unit
        && details.value(QStringLiteral("scope")).toString() == scope
        && details.value(QStringLiteral("available")).toBool();

    const auto audit = m_diagnostics->serviceAuditor()->entryFor(unit, scope);
    QString headline = QStringLiteral("%1 · %2 · %3").arg(unit, scopeLabel, activeState);
    if (hasSelectedDetails) {
        const qint64 restarts = details.value(QStringLiteral("restartCount"), -1).toLongLong();
        const qint64 memBytes = details.value(QStringLiteral("memoryCurrentBytes"), -1).toLongLong();
        const qint64 tasks = details.value(QStringLiteral("tasksCurrent"), -1).toLongLong();
        QStringList meta;
        if (restarts >= 0) meta << tr("Restarts: %1").arg(restarts);
        if (memBytes >= 0) meta << tr("Memory: %1").arg(formatBytes(static_cast<double>(memBytes)));
        if (tasks >= 0) meta << tr("Tasks: %1").arg(tasks);
        const QString result = details.value(QStringLiteral("result")).toString();
        if (!result.isEmpty() && result != QLatin1String("success"))
            meta << tr("Result: %1").arg(result);
        if (!meta.isEmpty())
            headline += QStringLiteral("  |  ") + meta.join(QStringLiteral(" · "));
    }
    m_svcDetailLabel->setText(headline);

    QString auditLine = audit.summary.isEmpty() ? details.value(QStringLiteral("description")).toString() : audit.summary;
    if (!actionable) {
        auditLine += tr(" · Read-only (requires administrator privileges to start/stop/restart system services)");
    }
    m_svcAuditLabel->setText(auditLine);
}

void SystemMonitorWindow::updateServices()
{
    if (m_stack->currentIndex() != PageServices)
        return;
    const QVariantList svcs = m_tasks->services();
    QList<QStringList> rows;
    QVariantList enrichedRows;
    rows.reserve(svcs.size());
    enrichedRows.reserve(svcs.size());

    for (const QVariant &v : svcs) {
        QVariantMap m = v.toMap();
        const QString unit = m.value(QStringLiteral("unit")).toString();
        const QString scope = m.value(QStringLiteral("scope")).toString();
        const auto audit = m_diagnostics->serviceAuditor()->entryFor(unit, scope);

        const QString scopeText = (scope == QLatin1String("system"))
            ? tr("System Service")
            : tr("User Service");
        const QString healthText = audit.healthLabel.isEmpty()
            ? (m.value(QStringLiteral("activeState")).toString() == QLatin1String("active") ? tr("Healthy") : tr("Inactive"))
            : audit.healthLabel;
        const QString restartsText = audit.restartCount >= 0
            ? QString::number(audit.restartCount)
            : QStringLiteral("—");

        QString healthStateStr = QStringLiteral("healthy");
        if (audit.healthState == MeoDiagnostics::ServiceHealthState::Failed)
            healthStateStr = QStringLiteral("failed");
        else if (audit.healthState == MeoDiagnostics::ServiceHealthState::Warning)
            healthStateStr = QStringLiteral("warning");
        else if (audit.healthState == MeoDiagnostics::ServiceHealthState::Inactive)
            healthStateStr = QStringLiteral("inactive");
        m.insert(QStringLiteral("healthState"), healthStateStr);

        rows.append({
            unit,
            scopeText,
            healthText,
            m.value(QStringLiteral("activeState")).toString(),
            m.value(QStringLiteral("subState")).toString(),
            restartsText,
            m.value(QStringLiteral("description")).toString()
        });
        enrichedRows.append(m);
    }
    m_serviceModel->setRows(rows, enrichedRows);
    updateServiceActionBar();
    updateHeader();
}

void SystemMonitorWindow::updateUsers()
{
    if (m_stack->currentIndex() != PageUsers)
        return;
    const QVariantList users = m_tasks->userSummaries();
    QList<QStringList> rows;
    rows.reserve(users.size());
    for (const QVariant &v : users) {
        const QVariantMap m = v.toMap();
        rows.append({
            m.value(QStringLiteral("user")).toString(),
            QString::number(m.value(QStringLiteral("processCount")).toInt()),
            QString::number(m.value(QStringLiteral("cpu")).toDouble(), 'f', 1) + QLatin1Char('%'),
            formatBytes(m.value(QStringLiteral("memoryBytes")).toDouble())
        });
    }
    m_userModel->setRows(rows, users);
    updateHeader();
}

void SystemMonitorWindow::updateProcessDetails()
{
    const QVariantMap d = m_tasks->selectedProcessDetails();
    const qint64 pid = d.value(QStringLiteral("pid")).toLongLong();
    const bool valid = pid > 0;
    for (auto *b : {m_detSuspendBtn, m_detEffBtn, m_detOpenDirBtn, m_detCopyCmdBtn, m_detEndBtn, m_detKillBtn})
        b->setEnabled(valid && d.value(QStringLiteral("canControl")).toBool());
    m_detOpenDirBtn->setEnabled(valid);
    m_detCopyCmdBtn->setEnabled(valid);

    if (!valid) {
        m_detailTitle->setText(tr("No process selected"));
        m_detailSubtitle->setText(tr("Double-click a process or click Details to inspect it"));
        for (int i = 0; i < 8; ++i)
            m_detailFields[i]->setText(QStringLiteral("—"));
        m_detailCmdEdit->clear();
        return;
    }

    const QString name = d.value(QStringLiteral("appName")).toString().isEmpty()
        ? d.value(QStringLiteral("name")).toString()
        : d.value(QStringLiteral("appName")).toString();
    m_detailTitle->setText(name);
    m_detailSubtitle->setText(QStringLiteral("PID %1 · %2").arg(pid).arg(d.value(QStringLiteral("desktopId")).toString()));
    m_detailFields[0]->setText(QStringLiteral("%1 / %2").arg(pid).arg(d.value(QStringLiteral("parentPid")).toLongLong()));
    m_detailFields[1]->setText(d.value(QStringLiteral("user")).toString());
    m_detailFields[2]->setText(stateLabel(d.value(QStringLiteral("state")).toString()));
    m_detailFields[3]->setText(QStringLiteral("%1 / %2").arg(d.value(QStringLiteral("threads")).toInt()).arg(d.value(QStringLiteral("nice")).toInt()));
    m_detailFields[4]->setText(QString::number(d.value(QStringLiteral("cpu")).toDouble(), 'f', 1) + QLatin1Char('%'));
    m_detailFields[5]->setText(formatBytes(d.value(QStringLiteral("memoryBytes")).toDouble()));
    m_detailFields[6]->setText(QStringLiteral("R %1 / W %2").arg(
        formatRate(d.value(QStringLiteral("diskReadBytesPerSecond")).toDouble()),
        formatRate(d.value(QStringLiteral("diskWriteBytesPerSecond")).toDouble())));
    m_detailFields[7]->setText(d.value(QStringLiteral("executable")).toString());
    m_detailCmdEdit->setPlainText(d.value(QStringLiteral("command")).toString());
    updateHeader();
}
