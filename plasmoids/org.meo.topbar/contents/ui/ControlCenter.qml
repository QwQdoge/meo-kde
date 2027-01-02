import QtQuick
import QtQuick.Layouts
import MeoUI 1.0
import MeoKDE 1.0
import Meo.System 1.0

Item {
    id: root

    // Retained only for compatibility with an already-open representation
    // during a live applet update.  The current layout uses two independent
    // surfaces, but this fallback must not fail while Plasma rebinds models.
    property var notifications: null

    function openMeoSettings() {
        Platform.openSettings()
    }

    function openMeoBluetoothSettings() {
        if (Platform.openSettings("bluetooth"))
            return
        Platform.openSettings()
    }
    property date currentDateTime: new Date()

    implicitWidth: 1120 * MeoTheme.globalScale
    implicitHeight: 548 * MeoTheme.globalScale
    Layout.minimumWidth: 700 * MeoTheme.globalScale
    Layout.minimumHeight: 420 * MeoTheme.globalScale
    Layout.preferredWidth: implicitWidth
    Layout.preferredHeight: implicitHeight

    Component.onCompleted: if (notifications)
                               notifications.lastRead = currentDateTime

    MeoMotionSurface {
        anchors.fill: parent
        color: MeoTheme.surfaceContainerLow
        radius: ShellMetrics.radiusPopup
        elevation: 3

        RowLayout {
            anchors.fill: parent
            anchors.margins: MeoTheme.space16
            spacing: MeoTheme.space16

            Item {
                Layout.fillHeight: true
                Layout.preferredWidth: 400 * MeoTheme.globalScale
                Layout.minimumWidth: 336 * MeoTheme.globalScale

                QuickSettingsHome {
                    anchors.fill: parent
                    // This legacy combined surface is still supported, but its
                    // daily settings handoff goes to Meo Settings first. KDE
                    // System Settings is only the no-Meo-install fallback.
                    onWifiDetailsRequested: root.openMeoSettings()
                    onBluetoothDetailsRequested: root.openMeoBluetoothSettings()
                    onPowerDetailsRequested: root.openMeoSettings()
                    onPowerRequested: powerMenu.open()
                }
            }

            MeoDivider {
                Layout.fillHeight: true
                orientation: "vertical"
            }

            MeoStatusCenter {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentDateTime: root.currentDateTime
                timeText: Qt.formatTime(root.currentDateTime, Qt.locale().timeFormat(Locale.ShortFormat))
                dateText: Qt.formatDate(root.currentDateTime, Qt.locale().dateFormat(Locale.LongFormat))
                unreadCount: root.notifications ? root.notifications.unreadNotificationsCount : 0

                notificationContent: Component {
                    NotificationCenterView {
                        notifications: root.notifications
                        currentDateTime: root.currentDateTime
                        showTitle: false
                        onSettingsRequested: {
                            Platform.openSettings("notifications")
                        }
                    }
                }
            }
        }
    }

    SessionMenu {
        id: powerMenu
    }
}
