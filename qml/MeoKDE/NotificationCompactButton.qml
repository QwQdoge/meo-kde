import QtQuick
import QtQuick.Controls as QQC2
import MeoUI 1.0

QQC2.AbstractButton {
    id: root
    PanelForeground {
        id: panelForeground
        target: root
    }
    property int unreadCount: 0
    property int activeJobsCount: 0
    property bool inhibited: false
    property bool active: false
    property bool showUnreadBadge: true
    signal statusCenterRequested()
    implicitWidth: Math.max(32 * MeoTheme.globalScale, ShellMetrics.topBarHeight)
    implicitHeight: ShellMetrics.topBarHeight
    hoverEnabled: true
    activeFocusOnTab: true
    Accessible.name: MeoI18n.translator.i18n("Notifications")
    Accessible.description: root.unreadCount > 0 ? MeoI18n.translator.i18n("%1 unread notifications", root.unreadCount) : MeoI18n.translator.i18n("No unread notifications")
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
            compactSurface.triggerFromKeyboard()
    }

    background: ShellTriggerSurface {
        id: compactSurface
        hovered: root.hovered
        pressed: root.down
        focused: root.visualFocus
        active: root.active
    }

    contentItem: Item {
        MeoIcon {
            anchors.centerIn: parent
            icon: root.inhibited ? "do_not_disturb_on"
                                 : (root.activeJobsCount > 0 ? "progress_activity" : "notifications")
            size: 20
            color: root.active ? MeoTheme.onPrimaryContainer : panelForeground.color

            Behavior on color {
                ColorAnimation {
                    duration: MeoTheme.motionDurationEffectDefault
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: MeoTheme.motionEasingStandard
                }
            }
        }

        MeoBadge {
            visible: root.showUnreadBadge && (root.unreadCount > 0 || root.activeJobsCount > 0)
            text: root.unreadCount > 0 ? root.unreadCount : root.activeJobsCount
            target: parent
        }
    }
}
