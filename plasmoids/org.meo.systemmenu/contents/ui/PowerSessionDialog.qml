import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import org.kde.plasma.private.sessions 2.0 as Sessions
import MeoUI 1.0
import MeoKDE 1.0

// Fullscreen ChromeOS-inspired power and session dialog owned by meo-kde.
// Replaces the unstyled compiled-in ksmserver-logout-greeter on Plasma 6.8+.
Window {
    id: dialog

    readonly property real s: MeoTheme.globalScale

    function open() {
        dialog.showFullScreen()
        dialog.requestActivate()
        card.opacity = 1
        card.scale = 1.0
        backdrop.opacity = 1
        contentScope.forceActiveFocus()
    }

    function close() {
        dialog.hide()
        card.opacity = 0
        card.scale = MeoTheme.reduceMotion ? 1.0 : 0.94
        backdrop.opacity = 0
    }

    visible: false
    flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.Tool
    color: "transparent"
    modality: Qt.ApplicationModal
    title: MeoI18n.translator.i18n("Power and session")

    Sessions.SessionManagement {
        id: sessionManagement
    }

    readonly property bool showShutdown: sessionManagement.canShutdown
    readonly property bool showRestart: sessionManagement.canReboot
    readonly property bool showSleep: sessionManagement.canSuspend
    readonly property bool showHibernate: sessionManagement.canHibernate
    readonly property bool showLogout: sessionManagement.canLogout
    readonly property int visibleActionCount: (showShutdown ? 1 : 0)
                                              + (showRestart ? 1 : 0)
                                              + (showSleep ? 1 : 0)
                                              + (showHibernate ? 1 : 0)
                                              + (showLogout ? 1 : 0)

    component PowerTile: Rectangle {
        id: tile
        property string label: ""
        property string iconName: ""
        property color badgeColor: MeoTheme.surfaceContainerHighest
        property color badgeIconColor: MeoTheme.contentOnSurface
        property color hoverColor: MeoTheme.surfaceContainerHigh
        property color borderHoverColor: Qt.rgba(MeoTheme.outline.r, MeoTheme.outline.g, MeoTheme.outline.b, 0.4)
        signal triggered()

        Layout.fillWidth: true
        Layout.preferredHeight: 112 * dialog.s
        Layout.minimumWidth: 108 * dialog.s
        radius: 20 * dialog.s
        color: tileMouse.pressed
               ? Qt.darker(tile.hoverColor, 1.06)
               : (tileMouse.containsMouse || tile.activeFocus ? tile.hoverColor : MeoTheme.surfaceContainer)
        border.width: tile.activeFocus ? Math.max(2, 2 * dialog.s) : Math.max(1, 1 * dialog.s)
        border.color: tile.activeFocus
                      ? MeoTheme.primary
                      : (tileMouse.containsMouse
                         ? tile.borderHoverColor
                         : Qt.rgba(MeoTheme.outlineVariant.r, MeoTheme.outlineVariant.g, MeoTheme.outlineVariant.b, 0.55))

        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: tile.label
        Accessible.onPressAction: tile.triggered()

        Behavior on color { ColorAnimation { duration: MeoTheme.motionDurationShort2; easing.type: Easing.BezierSpline; easing.bezierCurve: MeoTheme.motionEasingStandard } }
        Behavior on border.color { ColorAnimation { duration: MeoTheme.motionDurationShort2; easing.type: Easing.BezierSpline; easing.bezierCurve: MeoTheme.motionEasingStandard } }

        scale: tileMouse.pressed ? 0.96 : 1.0
        Behavior on scale { NumberAnimation { duration: MeoTheme.motionDurationShort2; easing.type: Easing.BezierSpline; easing.bezierCurve: MeoTheme.motionEasingStandard } }

        ColumnLayout {
            anchors.centerIn: parent
            width: parent.width - 16 * dialog.s
            spacing: 10 * dialog.s

            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: 48 * dialog.s
                Layout.preferredHeight: 48 * dialog.s
                radius: 24 * dialog.s
                color: tile.badgeColor

                MeoIcon {
                    anchors.centerIn: parent
                    icon: tile.iconName
                    size: 24
                    weight: 500
                    fill: tileMouse.containsMouse || tile.activeFocus
                    color: tile.badgeIconColor
                }
            }

            Text {
                Layout.fillWidth: true
                text: tile.label
                color: MeoTheme.contentOnSurface
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                font.family: MeoTheme.typefacePlain
                font.pixelSize: 13 * dialog.s
                font.weight: Font.Medium
            }
        }

        Keys.onReturnPressed: tile.triggered()
        Keys.onEnterPressed: tile.triggered()
        Keys.onSpacePressed: tile.triggered()

        MouseArea {
            id: tileMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: tile.triggered()
        }
    }

    FocusScope {
        id: contentScope
        anchors.fill: parent
        focus: true
        Keys.onEscapePressed: dialog.close()

        // Dimmed atmospheric backdrop (click anywhere outside card to cancel)
        Rectangle {
            id: backdrop
            anchors.fill: parent
            color: Qt.rgba(MeoTheme.scrim.r, MeoTheme.scrim.g, MeoTheme.scrim.b, 0.62)
            opacity: 0
            Behavior on opacity { NumberAnimation { duration: MeoTheme.motionDurationShort4; easing.type: Easing.BezierSpline; easing.bezierCurve: MeoTheme.motionEasingEmphasizedDecelerate } }

            MouseArea {
                anchors.fill: parent
                onClicked: dialog.close()
            }
        }

        // Soft elevation halo behind the card
        Rectangle {
            anchors.centerIn: card
            width: card.width + 24 * dialog.s
            height: card.height + 24 * dialog.s
            radius: card.radius + 12 * dialog.s
            color: Qt.rgba(MeoTheme.shadow.r, MeoTheme.shadow.g, MeoTheme.shadow.b, 0.28)
            opacity: card.opacity
        }

        // Centered ChromeOS-style power & session card
        Rectangle {
            id: card
            anchors.centerIn: parent
            width: Math.min(parent.width - 48 * dialog.s,
                            dialog.visibleActionCount >= 4 ? 620 * dialog.s : 480 * dialog.s)
            implicitHeight: cardContent.implicitHeight + 56 * dialog.s
            height: implicitHeight
            radius: 28 * dialog.s
            color: MeoTheme.surface
            border.width: Math.max(1, 1 * dialog.s)
            border.color: Qt.rgba(MeoTheme.outlineVariant.r, MeoTheme.outlineVariant.g, MeoTheme.outlineVariant.b, 0.7)

            opacity: 0
            scale: MeoTheme.reduceMotion ? 1.0 : 0.94
            Behavior on opacity { NumberAnimation { duration: MeoTheme.motionDurationShort4; easing.type: Easing.BezierSpline; easing.bezierCurve: MeoTheme.motionEasingEmphasizedDecelerate } }
            Behavior on scale { NumberAnimation { duration: MeoTheme.motionDurationShort4; easing.type: Easing.BezierSpline; easing.bezierCurve: MeoTheme.motionEasingEmphasizedDecelerate } }

            // Block backdrop click-to-dismiss inside the card
            MouseArea {
                anchors.fill: parent
            }

            ColumnLayout {
                id: cardContent
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 28 * dialog.s
                anchors.rightMargin: 28 * dialog.s
                spacing: 22 * dialog.s

                // Header
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 10 * dialog.s

                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: 48 * dialog.s
                        Layout.preferredHeight: 48 * dialog.s
                        radius: 16 * dialog.s
                        color: MeoTheme.surfaceContainerHigh

                        Image {
                            anchors.centerIn: parent
                            source: "file:///usr/share/pixmaps/meoarch-logo.svg"
                            width: 28 * dialog.s
                            height: 28 * dialog.s
                            fillMode: Image.PreserveAspectFit
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: MeoI18n.translator.i18n("Power and session")
                        color: MeoTheme.contentOnSurface
                        horizontalAlignment: Text.AlignHCenter
                        font.family: MeoTheme.typefacePlain
                        font.pixelSize: 22 * dialog.s
                        font.weight: Font.DemiBold
                    }
                }

                // Action tiles
                GridLayout {
                    Layout.fillWidth: true
                    columns: Math.max(1, Math.min(4, dialog.visibleActionCount))
                    columnSpacing: 12 * dialog.s
                    rowSpacing: 12 * dialog.s

                    PowerTile {
                        visible: dialog.showShutdown
                        label: MeoI18n.translator.i18n("Shut down")
                        iconName: "power_settings_new"
                        badgeColor: MeoTheme.errorContainer
                        badgeIconColor: MeoTheme.contentOnErrorContainer
                        hoverColor: Qt.rgba(MeoTheme.errorContainer.r, MeoTheme.errorContainer.g, MeoTheme.errorContainer.b, 0.35)
                        borderHoverColor: Qt.rgba(MeoTheme.error.r, MeoTheme.error.g, MeoTheme.error.b, 0.5)
                        onTriggered: {
                            dialog.close()
                            sessionManagement.requestShutdown(Sessions.SessionManagement.Skip)
                        }
                    }

                    PowerTile {
                        visible: dialog.showRestart
                        label: MeoI18n.translator.i18n("Restart")
                        iconName: "restart_alt"
                        badgeColor: MeoTheme.primaryContainer
                        badgeIconColor: MeoTheme.contentOnPrimaryContainer
                        hoverColor: Qt.rgba(MeoTheme.primaryContainer.r, MeoTheme.primaryContainer.g, MeoTheme.primaryContainer.b, 0.45)
                        borderHoverColor: Qt.rgba(MeoTheme.primary.r, MeoTheme.primary.g, MeoTheme.primary.b, 0.5)
                        onTriggered: {
                            dialog.close()
                            sessionManagement.requestReboot(Sessions.SessionManagement.Skip)
                        }
                    }

                    PowerTile {
                        visible: dialog.showSleep
                        label: MeoI18n.translator.i18n("Sleep")
                        iconName: "bedtime"
                        badgeColor: MeoTheme.surfaceContainerHighest
                        badgeIconColor: MeoTheme.contentOnSurface
                        onTriggered: {
                            dialog.close()
                            sessionManagement.suspend()
                        }
                    }

                    PowerTile {
                        visible: dialog.showHibernate
                        label: MeoI18n.translator.i18n("Hibernate")
                        iconName: "bedtime"
                        badgeColor: MeoTheme.surfaceContainerHighest
                        badgeIconColor: MeoTheme.contentOnSurface
                        onTriggered: {
                            dialog.close()
                            sessionManagement.hibernate()
                        }
                    }

                    PowerTile {
                        visible: dialog.showLogout
                        label: MeoI18n.translator.i18n("Sign out")
                        iconName: "logout"
                        badgeColor: MeoTheme.surfaceContainerHighest
                        badgeIconColor: MeoTheme.contentOnSurface
                        onTriggered: {
                            dialog.close()
                            sessionManagement.requestLogout(Sessions.SessionManagement.Skip)
                        }
                    }
                }

                // Footer
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 12 * dialog.s

                    MeoButton {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: 160 * dialog.s
                        text: MeoI18n.translator.i18n("Cancel")
                        type: "tonal"
                        icon.name: "close"
                        onClicked: dialog.close()
                    }

                    Text {
                        Layout.fillWidth: true
                        text: MeoI18n.translator.i18n("Applications with unsaved work may ask you before closing.")
                        color: MeoTheme.contentOnSurfaceVariant
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        font.family: MeoTheme.typefacePlain
                        font.pixelSize: 12 * dialog.s
                    }
                }
            }
        }
    }
}
