#pragma once

#include <QEvent>
#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QRegion>
#include <QVariantList>
#include <QWindow>

/**
 * Asks the compositor to apply Gaussian blur and subtle frosted contrast behind
 * rounded regions of a shell popup window (KWin's Blur & BackgroundContrast
 * effects via KWindowEffects). Re-applies on QEvent::Expose/Show/Resize so
 * Wayland wl_surface blur regions are always committed reliably.
 */
class WindowBlur : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QWindow *window READ window WRITE setWindow NOTIFY windowChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    // Single rounded surface to blur, in window coordinates, and its corner radius.
    Q_PROPERTY(QRectF rect READ rect WRITE setRect NOTIFY rectChanged)
    Q_PROPERTY(qreal radius READ radius WRITE setRadius NOTIFY radiusChanged)
    // Optional list of {x, y, width, height, radius} maps for multi-card popups
    // with transparent gaps between floating cards.
    Q_PROPERTY(QVariantList rects READ rects WRITE setRects NOTIFY rectsChanged)

public:
    explicit WindowBlur(QObject *parent = nullptr);
    ~WindowBlur() override;

    QWindow *window() const { return m_window; }
    void setWindow(QWindow *window);
    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    QRectF rect() const { return m_rect; }
    void setRect(const QRectF &rect);
    qreal radius() const { return m_radius; }
    void setRadius(qreal radius);
    QVariantList rects() const { return m_rects; }
    void setRects(const QVariantList &rects);

    static QRegion roundedRegion(const QRectF &rect, qreal radius);

Q_SIGNALS:
    void windowChanged();
    void enabledChanged();
    void rectChanged();
    void radiusChanged();
    void rectsChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void scheduleApply();
    void apply();
    void withdraw();
    QRegion buildRegion() const;

    QPointer<QWindow> m_window;
    bool m_enabled = false;
    bool m_applied = false;
    bool m_applyScheduled = false;
    QRectF m_rect;
    qreal m_radius = 0;
    QVariantList m_rects;
};
