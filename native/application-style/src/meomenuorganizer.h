#pragma once

#include "meostylehelper.h"

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QSet>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>
#include <QtCore/QStringList>
#include <QtGui/QAction>
#include <QtGui/QKeySequence>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QWidgetAction>

namespace MeoMenuDetail {

inline QPainterPath variableRoundedRectPath(const QRectF &r, qreal tl, qreal tr, qreal br, qreal bl)
{
    const qreal maxR = qMin(r.width(), r.height()) / 2.0;
    tl = qBound<qreal>(0.0, tl, maxR);
    tr = qBound<qreal>(0.0, tr, maxR);
    br = qBound<qreal>(0.0, br, maxR);
    bl = qBound<qreal>(0.0, bl, maxR);

    QPainterPath path;
    path.moveTo(r.left() + tl, r.top());
    path.lineTo(r.right() - tr, r.top());
    if (tr > 0.0)
        path.arcTo(QRectF(r.right() - 2.0 * tr, r.top(), 2.0 * tr, 2.0 * tr), 90.0, -90.0);
    path.lineTo(r.right(), r.bottom() - br);
    if (br > 0.0)
        path.arcTo(QRectF(r.right() - 2.0 * br, r.bottom() - 2.0 * br, 2.0 * br, 2.0 * br), 0.0, -90.0);
    path.lineTo(r.left() + bl, r.bottom());
    if (bl > 0.0)
        path.arcTo(QRectF(r.left(), r.bottom() - 2.0 * bl, 2.0 * bl, 2.0 * bl), -90.0, -90.0);
    path.lineTo(r.left(), r.top() + tl);
    if (tl > 0.0)
        path.arcTo(QRectF(r.left(), r.top(), 2.0 * tl, 2.0 * tl), 180.0, -90.0);
    path.closeSubpath();
    return path;
}

struct GroupPosition {
    bool hasAbove = false;
    bool hasBelow = false;
};

inline GroupPosition menuItemGroupPosition(const QMenu *menu, const QRect &itemRect)
{
    GroupPosition pos;
    if (!menu)
        return pos;
    QAction *current = menu->actionAt(itemRect.center());
    if (!current || current->isSeparator() || qobject_cast<QWidgetAction *>(current))
        return pos;

    const QList<QAction *> actions = menu->actions();
    const int idx = actions.indexOf(current);
    if (idx < 0)
        return pos;

    for (int i = idx - 1; i >= 0; --i) {
        QAction *a = actions.at(i);
        if (!a || !a->isVisible())
            continue;
        if (a->isSeparator() || qobject_cast<QWidgetAction *>(a))
            break;
        pos.hasAbove = true;
        break;
    }
    for (int i = idx + 1; i < actions.size(); ++i) {
        QAction *a = actions.at(i);
        if (!a || !a->isVisible())
            continue;
        if (a->isSeparator() || qobject_cast<QWidgetAction *>(a))
            break;
        pos.hasBelow = true;
        break;
    }
    return pos;
}

inline QString cleanActionLabel(const QAction *action)
{
    if (!action)
        return {};
    QString text = action->text();
    text.replace(QStringLiteral("&&"), QStringLiteral("\x01"));
    text.remove(QLatin1Char('&'));
    text.replace(QStringLiteral("\x01"), QStringLiteral("&"));
    text = text.trimmed();
    const QKeySequence shortcut = action->shortcut();
    if (!shortcut.isEmpty())
        return QStringLiteral("%1 (%2)").arg(text, shortcut.toString(QKeySequence::NativeText));
    return text;
}

inline QString classifyQuickAction(const QAction *action)
{
    if (!action || action->isSeparator() || action->menu() || qobject_cast<const QWidgetAction *>(action))
        return {};
    const QString icon = action->icon().name().toLower();
    const QString obj = action->objectName().toLower();
    const QKeySequence sc = action->shortcut();

    if (icon == QLatin1String("edit-cut") || obj == QLatin1String("edit_cut")
        || (!sc.isEmpty() && sc.matches(QKeySequence::Cut) == QKeySequence::ExactMatch))
        return QStringLiteral("cut");
    if (icon == QLatin1String("edit-copy") || obj == QLatin1String("edit_copy")
        || (!sc.isEmpty() && sc.matches(QKeySequence::Copy) == QKeySequence::ExactMatch))
        return QStringLiteral("copy");
    if (icon == QLatin1String("edit-paste") || obj == QLatin1String("edit_paste")
        || (!sc.isEmpty() && sc.matches(QKeySequence::Paste) == QKeySequence::ExactMatch))
        return QStringLiteral("paste");
    if (icon == QLatin1String("edit-rename") || obj == QLatin1String("rename")
        || obj == QLatin1String("renamefile"))
        return QStringLiteral("rename");
    if (icon == QLatin1String("user-trash") || icon == QLatin1String("edit-delete")
        || obj == QLatin1String("move_to_trash") || obj == QLatin1String("trash")
        || obj == QLatin1String("delete")
        || (!sc.isEmpty() && sc.matches(QKeySequence::Delete) == QKeySequence::ExactMatch))
        return QStringLiteral("trash");
    if (icon == QLatin1String("view-refresh") || obj == QLatin1String("view_refresh")
        || (!sc.isEmpty() && sc.matches(QKeySequence::Refresh) == QKeySequence::ExactMatch))
        return QStringLiteral("refresh");
    if (icon == QLatin1String("edit-select-all") || obj == QLatin1String("edit_select_all")
        || (!sc.isEmpty() && sc.matches(QKeySequence::SelectAll) == QKeySequence::ExactMatch))
        return QStringLiteral("select_all");
    return {};
}

inline QIcon quickActionIcon(const QAction *action, const QString &kind)
{
    if (action && !action->icon().isNull())
        return action->icon();
    if (kind == QLatin1String("cut"))
        return QIcon::fromTheme(QStringLiteral("edit-cut"));
    if (kind == QLatin1String("copy"))
        return QIcon::fromTheme(QStringLiteral("edit-copy"));
    if (kind == QLatin1String("paste"))
        return QIcon::fromTheme(QStringLiteral("edit-paste"));
    if (kind == QLatin1String("rename"))
        return QIcon::fromTheme(QStringLiteral("edit-rename"), QIcon::fromTheme(QStringLiteral("edit")));
    if (kind == QLatin1String("trash"))
        return QIcon::fromTheme(QStringLiteral("user-trash"), QIcon::fromTheme(QStringLiteral("edit-delete")));
    if (kind == QLatin1String("refresh"))
        return QIcon::fromTheme(QStringLiteral("view-refresh"));
    if (kind == QLatin1String("select_all"))
        return QIcon::fromTheme(QStringLiteral("edit-select-all"));
    return {};
}

inline bool isPropertiesAction(const QAction *action)
{
    if (!action || action->isSeparator() || action->menu() || qobject_cast<const QWidgetAction *>(action))
        return false;
    const QString icon = action->icon().name().toLower();
    const QString obj = action->objectName().toLower();
    return icon == QLatin1String("document-properties")
        || obj == QLatin1String("properties")
        || obj == QLatin1String("file_properties");
}

struct ContextMenuPrefs {
    bool compactActionBar = true;
    bool isolateProperties = true;
    QStringList quickActions = {
        QStringLiteral("cut"),
        QStringLiteral("copy"),
        QStringLiteral("paste"),
        QStringLiteral("rename"),
        QStringLiteral("trash"),
    };
};

inline ContextMenuPrefs loadContextMenuPrefs()
{
    ContextMenuPrefs prefs;
    const QString configDir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    if (configDir.isEmpty())
        return prefs;
    QSettings settings(configDir + QStringLiteral("/meo-shellrc"), QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("ContextMenu"));
    prefs.compactActionBar = settings.value(QStringLiteral("CompactActionBar"), true).toBool();
    prefs.isolateProperties = settings.value(QStringLiteral("IsolateProperties"), true).toBool();
    const QVariant rawQuick = settings.value(QStringLiteral("QuickActions"));
    if (rawQuick.isValid()) {
        QStringList parsed;
        const QStringList parts = rawQuick.typeId() == QMetaType::QStringList
            ? rawQuick.toStringList()
            : rawQuick.toString().split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (const QString &item : parts) {
            const QString clean = item.trimmed().toLower();
            if (!clean.isEmpty())
                parsed.append(clean);
        }
        if (!parsed.isEmpty())
            prefs.quickActions = parsed;
    }
    settings.endGroup();
    return prefs;
}

class MeoQuickActionBar final : public QWidget
{
public:
    explicit MeoQuickActionBar(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setAttribute(Qt::WA_TranslucentBackground, true);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QPalette pal = palette();
        const QColor window = pal.color(QPalette::Active, QPalette::Window);
        const QColor alt = pal.color(QPalette::Active, QPalette::AlternateBase);
        const QColor fill = (alt.isValid() && alt != window)
            ? alt
            : MeoStyleHelper::blend(window, pal.color(QPalette::Active, QPalette::WindowText),
                                    window.lightnessF() < 0.5 ? 0.08 : 0.05);
        const QRectF card = QRectF(rect()).adjusted(2.0, 2.0, -2.0, -2.0);
        MeoStyleHelper::drawRoundedSurface(&painter, card, MeoStyleHelper::corner(14.0), fill);
    }
};

class MeoMenuOrganizer final : public QObject
{
public:
    explicit MeoMenuOrganizer(QMenu *menu)
        : QObject(menu)
        , m_menu(menu)
    {
        setObjectName(QStringLiteral("MeoMenuOrganizer"));
        connect(menu, &QMenu::aboutToShow, this, &MeoMenuOrganizer::organize);
        connect(menu, &QMenu::aboutToHide, this, &MeoMenuOrganizer::restore);
    }

    ~MeoMenuOrganizer() override
    {
        restore();
    }

private:
    void organize()
    {
        if (!m_menu || m_active)
            return;
        // Skip menubar dropdowns and nested submenus so top-bar File/Edit menus
        // and 2nd-level submenus keep predictable structure while still getting
        // MeoStyle's connected-group cards and subtle dividers.
        if (qobject_cast<QMenuBar *>(m_menu->parentWidget())
            || qobject_cast<QMenu *>(m_menu->parentWidget()))
            return;

        const ContextMenuPrefs prefs = loadContextMenuPrefs();
        if (!prefs.compactActionBar && !prefs.isolateProperties)
            return;

        const QList<QAction *> initialActions = m_menu->actions();
        if (initialActions.size() < 3)
            return;

        m_active = true;

        // 1. Compact icon-only quick action bar (Cut / Copy / Paste / Rename / Trash ...)
        if (prefs.compactActionBar) {
            QList<QPair<int, QAction *>> matched;
            QSet<QString> seenKinds;
            for (QAction *action : initialActions) {
                if (!action || !action->isVisible())
                    continue;
                const QString kind = classifyQuickAction(action);
                if (kind.isEmpty() || seenKinds.contains(kind))
                    continue;
                const int order = prefs.quickActions.indexOf(kind);
                if (order < 0)
                    continue;
                // Resolve standard FDO theme icon if the app omitted an icon
                // (e.g. plain QLineEdit / QTextEdit context menus).
                if (quickActionIcon(action, kind).isNull())
                    continue;
                seenKinds.insert(kind);
                matched.append({order, action});
            }

            if (matched.size() >= 2) {
                std::sort(matched.begin(), matched.end(),
                          [](const auto &a, const auto &b) { return a.first < b.first; });

                auto *barWidget = new MeoQuickActionBar(m_menu);
                auto *layout = new QHBoxLayout(barWidget);
                layout->setContentsMargins(6, 5, 6, 5);
                layout->setSpacing(4);

                for (const auto &entry : matched) {
                    QAction *orig = entry.second;
                    const QString kind = classifyQuickAction(orig);
                    auto *btn = new QToolButton(barWidget);
                    btn->setIcon(quickActionIcon(orig, kind));
                    btn->setIconSize(QSize(18, 18));
                    btn->setToolButtonStyle(Qt::ToolButtonIconOnly);
                    btn->setAutoRaise(true);
                    btn->setEnabled(orig->isEnabled());
                    btn->setToolTip(cleanActionLabel(orig));
                    btn->setAccessibleName(cleanActionLabel(orig));
                    btn->setFixedSize(36, 34);
                    QPointer<QAction> origPtr(orig);
                    QPointer<QMenu> menuPtr(m_menu);
                    connect(btn, &QToolButton::clicked, barWidget, [origPtr, menuPtr]() {
                        if (menuPtr)
                            menuPtr->close();
                        if (origPtr && origPtr->isEnabled())
                            origPtr->trigger();
                    });
                    layout->addWidget(btn);

                    orig->setVisible(false);
                    m_hiddenActions.append(orig);
                }
                layout->addStretch(1);

                auto *barAction = new QWidgetAction(m_menu);
                barAction->setDefaultWidget(barWidget);
                QAction *firstAction = initialActions.first();
                m_menu->insertAction(firstAction, barAction);
                m_injectedActions.append(barAction);

                QAction *sep = m_menu->insertSeparator(firstAction);
                m_injectedActions.append(sep);
            }
        }

        // 2. Isolate Properties in its own clean standalone bottom group.
        if (prefs.isolateProperties) {
            QAction *propsAction = nullptr;
            const QList<QAction *> currentActions = m_menu->actions();
            for (QAction *action : currentActions) {
                if (action && action->isVisible() && isPropertiesAction(action)) {
                    propsAction = action;
                    break;
                }
            }
            if (propsAction) {
                const int idx = currentActions.indexOf(propsAction);
                // Remember original successor so we can restore exact order on hide.
                m_movedProperties = propsAction;
                m_propertiesNextAction = (idx + 1 < currentActions.size()) ? currentActions.at(idx + 1) : nullptr;
                m_menu->removeAction(propsAction);
                QAction *sep = m_menu->addSeparator();
                m_injectedActions.append(sep);
                m_menu->addAction(propsAction);
            }
        }

        // 3. Collapse any consecutive, leading, or trailing duplicate separators.
        bool prevWasSeparator = true;
        QAction *lastVisibleSeparator = nullptr;
        for (QAction *action : m_menu->actions()) {
            if (!action || !action->isVisible())
                continue;
            if (action->isSeparator() && action->text().isEmpty()) {
                if (prevWasSeparator) {
                    action->setVisible(false);
                    m_hiddenActions.append(action);
                } else {
                    prevWasSeparator = true;
                    lastVisibleSeparator = action;
                }
            } else {
                prevWasSeparator = false;
                lastVisibleSeparator = nullptr;
            }
        }
        if (lastVisibleSeparator) {
            lastVisibleSeparator->setVisible(false);
            m_hiddenActions.append(lastVisibleSeparator);
        }
    }

    void restore()
    {
        if (!m_active)
            return;
        m_active = false;
        if (!m_menu)
            return;

        if (m_movedProperties) {
            m_menu->removeAction(m_movedProperties);
            if (m_propertiesNextAction && m_menu->actions().contains(m_propertiesNextAction))
                m_menu->insertAction(m_propertiesNextAction, m_movedProperties);
            else
                m_menu->addAction(m_movedProperties);
            m_movedProperties = nullptr;
            m_propertiesNextAction = nullptr;
        }

        for (const QPointer<QAction> &injected : std::as_const(m_injectedActions)) {
            if (injected) {
                m_menu->removeAction(injected);
                injected->deleteLater();
            }
        }
        m_injectedActions.clear();

        for (const QPointer<QAction> &hidden : std::as_const(m_hiddenActions)) {
            if (hidden)
                hidden->setVisible(true);
        }
        m_hiddenActions.clear();
    }

    QPointer<QMenu> m_menu;
    bool m_active = false;
    QList<QPointer<QAction>> m_hiddenActions;
    QList<QPointer<QAction>> m_injectedActions;
    QPointer<QAction> m_movedProperties;
    QPointer<QAction> m_propertiesNextAction;
};

} // namespace MeoMenuDetail
