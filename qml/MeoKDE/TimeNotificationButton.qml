import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import MeoUI 1.0

// One compact interaction target shared by every clock/notification applet.
// The notification glyph is deliberately non-interactive: nesting a second
// button inside the clock caused duplicate popup toggles and split feedback.
QQC2.AbstractButton {
    id: root

    PanelForeground {
        id: panelForeground
        target: root
    }

    property date currentDateTime: new Date()
    property int unreadCount: 0
    property int activeJobsCount: 0
    property int jobsPercentage: 0
    property bool inhibited: false
    property real textScale: 1.0
    property bool showDate: true
    property bool showSeconds: false
    property bool showNotifications: true
    property bool showUnreadBadge: true
    property bool use24HourClock: true
    property bool active: false
    readonly property bool hasNotificationState: unreadCount > 0
                                                 || activeJobsCount > 0
                                                 || inhibited

    signal statusCenterRequested()

    implicitWidth: timeContent.implicitWidth + leftPadding + rightPadding
    implicitHeight: ShellMetrics.topBarItemHeight
    leftPadding: MeoTheme.space8
    rightPadding: MeoTheme.space8
    hoverEnabled: true
    activeFocusOnTab: true
    Accessible.name: MeoI18n.translator.i18n("Time, calendar, and notifications")
    Accessible.description: {
        const time = Qt.formatTime(root.currentDateTime,
                                   root.use24HourClock
                                   ? (root.showSeconds ? "hh:mm:ss" : "hh:mm")
                                   : (root.showSeconds ? "h:mm:ss AP" : "h:mm AP"))
        const date = root.showDate
                   ? Qt.formatDate(root.currentDateTime, Qt.locale().dateFormat(Locale.ShortFormat)) : ""
        const timeAndDate = date === "" ? time
                                         : MeoI18n.translator.i18n("%1 · %2", time, date)
        const notificationState = root.inhibited
                                ? MeoI18n.translator.i18n("Do Not Disturb is on")
                                : (root.unreadCount > 0
                                   ? MeoI18n.translator.i18n("%1 unread notifications", root.unreadCount)
                                   : (root.activeJobsCount > 0
                                      ? MeoI18n.translator.i18n("%1 background tasks, %2 percent complete", root.activeJobsCount, root.jobsPercentage)
                                      : MeoI18n.translator.i18n("No unread notifications")))
        return MeoI18n.translator.i18n("%1 · %2", timeAndDate, notificationState)
    }
    onClicked: statusCenterRequested()

    MeoInteractionMotion {
        id: interactionMotion
        hovered: root.hovered
        pressed: root.down
        active: root.active
        // Calm: a gentle 0.98 press and no lift. Buttons pinned to the screen
        // edge should not jump or grow when their popup opens.
        motionProfile: "calm"
        speed: "fast"
    }

    transform: [
        Translate { y: interactionMotion.resolvedOffsetY },
        Scale {
            origin.x: root.width / 2
            origin.y: root.height / 2
            xScale: interactionMotion.resolvedScale
            yScale: interactionMotion.resolvedScale
        }
    ]

    Keys.onPressed: event => {
        if (!event.isAutoRepeat
                && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter
                    || event.key === Qt.Key_Space))
            statusSurface.triggerFromKeyboard()
    }

    background: ShellTriggerSurface {
        id: statusSurface
        hovered: root.hovered
        pressed: root.down
        focused: root.visualFocus
        active: root.active
    }

    contentItem: RowLayout {
        id: timeContent
        spacing: MeoTheme.space4

        RowLayout {
            spacing: MeoTheme.space4
            Layout.alignment: Qt.AlignVCenter

            MeoText {
                Layout.alignment: Qt.AlignVCenter
                text: Qt.formatTime(root.currentDateTime,
                                    root.use24HourClock
                                    ? (root.showSeconds ? "hh:mm:ss" : "hh:mm")
                                    : (root.showSeconds ? "h:mm:ss AP" : "h:mm AP"))
                typeRole: "label"
                typeSize: "medium"
                emphasized: true
                fontScaleOverride: root.textScale
                color: root.active ? MeoTheme.onPrimaryContainer : panelForeground.color
            }

            MeoText {
                Layout.alignment: Qt.AlignVCenter
                visible: root.showDate
                text: Qt.formatDate(root.currentDateTime, Qt.locale().dateFormat(Locale.ShortFormat))
                typeRole: "label"
                typeSize: "small"
                fontScaleOverride: root.textScale
                color: root.active ? MeoTheme.onPrimaryContainer : panelForeground.color
            }
        }

        Item {
            visible: root.showNotifications && root.hasNotificationState
            Layout.leftMargin: MeoTheme.space2
            implicitWidth: 20 * MeoTheme.globalScale
            implicitHeight: width

            MeoIcon {
                anchors.centerIn: parent
                icon: root.inhibited ? "do_not_disturb_on"
                                     : (root.activeJobsCount > 0 && root.unreadCount === 0
                                        ? "progress_activity" : "notifications")
                size: Math.round(ShellMetrics.topBarIconSize)
                color: root.active
                       ? MeoTheme.onPrimaryContainer
                       : (root.inhibited || root.unreadCount > 0
                          ? MeoTheme.primary : MeoTheme.onSurface)
            }

            MeoBadge {
                visible: root.showUnreadBadge
                         && (root.unreadCount > 0 || root.activeJobsCount > 0)
                text: root.unreadCount > 0 ? root.unreadCount : root.activeJobsCount
                target: parent
            }
        }
    }
}
