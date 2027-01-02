import QtQuick
import QtQuick.Layouts
import org.kde.plasma.private.sessions
import MeoUI

// ChromeOS-inspired power and session dialog for ksmserver-logout-greeter.
// KSMServer supplies the signals and capability properties below.
Item {
    id: root
    width: screenGeometry.width
    height: screenGeometry.height

    signal logoutRequested()
    signal haltRequested()
    signal haltUpdateRequested()
    signal suspendRequested(int spdMethod)
    signal rebootRequested()
    signal rebootRequested2(int opt)
    signal rebootUpdateRequested()
    signal cancelRequested()
    signal lockScreenRequested()
    signal cancelSoftwareUpdateRequested()

    readonly property bool showAllOptions: sdtype === ShutdownType.ShutdownTypeDefault
    readonly property string requestedTitle: {
        if (sdtype === ShutdownType.ShutdownTypeReboot)
            return softwareUpdatePending ? qsTr("Install updates and restart") : qsTr("Restart your computer")
        if (sdtype === ShutdownType.ShutdownTypeHalt)
            return softwareUpdatePending ? qsTr("Install updates and shut down") : qsTr("Shut down your computer")
        if (sdtype === ShutdownType.ShutdownTypeNone)
            return qsTr("Sign out of this session")
        return qsTr("Power and session")
    }

    readonly property bool showSleep: spdMethods.SuspendState && root.showAllOptions
    readonly property bool showHibernate: spdMethods.HibernateState && root.showAllOptions
    readonly property bool showRestart: maysd && (root.showAllOptions || sdtype === ShutdownType.ShutdownTypeReboot)
    readonly property bool showShutdown: maysd && (root.showAllOptions || sdtype === ShutdownType.ShutdownTypeHalt)
    readonly property bool showLogout: canLogout && (root.showAllOptions || sdtype === ShutdownType.ShutdownTypeNone)
    readonly property int visibleActionCount: (showShutdown ? 1 : 0)
                                              + (showRestart ? 1 : 0)
                                              + (showSleep ? 1 : 0)
                                              + (showHibernate ? 1 : 0)
                                              + (showLogout ? 1 : 0)

    readonly property real s: MeoTheme.globalScale

    // Reusable ChromeOS-style rounded action tile
    component PowerTile: Rectangle {
        id: tile
        property string label: ""
        property string iconName: ""
        property color badgeColor: MeoTheme.surfaceContainerHighest
        property color badgeIconColor: MeoTheme.contentOnSurface
        property color hoverColor: MeoTheme.surfaceContainerHigh
        property color borderHoverColor: Qt.rgba(MeoTheme.outline.r, MeoTheme.outline.g, MeoTheme.outline.b, 0.36)
        signal triggered()

        Layout.fillWidth: true
        Layout.preferredHeight: 112 * root.s
        Layout.minimumWidth: 108 * root.s
        radius: 20 * root.s
        color: tileMouse.pressed
               ? Qt.darker(tile.hoverColor, 1.06)
               : (tileMouse.containsMouse || tile.activeFocus ? tile.hoverColor : MeoTheme.surfaceContainer)
        border.width: tile.activeFocus ? Math.max(2, 2 * root.s) : Math.max(1, 1 * root.s)
        border.color: tile.activeFocus
                      ? MeoTheme.primary
                      : (tileMouse.containsMouse
                         ? tile.borderHoverColor
                         : Qt.rgba(MeoTheme.outlineVariant.r, MeoTheme.outlineVariant.g, MeoTheme.outlineVariant.b, 0.5))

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
            width: parent.width - 16 * root.s
            spacing: 10 * root.s

            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                width: 48 * root.s
                height: 48 * root.s
                radius: 24 * root.s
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
                font.pixelSize: 13 * root.s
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

    // Soft atmospheric backdrop (clicking outside the card cancels)
    Image {
        anchors.fill: parent
        source: "file:///usr/share/wallpapers/MeoArch/meoarch_default.jpg"
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
    }

    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(MeoTheme.scrim.r, MeoTheme.scrim.g, MeoTheme.scrim.b, 0.56)

        MouseArea {
            anchors.fill: parent
            onClicked: root.cancelRequested()
        }
    }

    SessionsModel {
        id: otherSessions
        includeUnusedSessions: false
        includeOwnSession: false
    }

    Keys.onEscapePressed: root.cancelRequested()

    // Subtle elevation halo behind the dialog card
    Rectangle {
        anchors.centerIn: card
        width: card.width + 20 * root.s
        height: card.height + 20 * root.s
        radius: card.radius + 10 * root.s
        color: Qt.rgba(MeoTheme.shadow.r, MeoTheme.shadow.g, MeoTheme.shadow.b, 0.22)
        opacity: card.opacity
    }

    // Centered ChromeOS-style power & session card
    Rectangle {
        id: card
        anchors.centerIn: parent
        width: Math.min(parent.width - 48 * root.s,
                        root.visibleActionCount >= 4 ? 620 * root.s : 480 * root.s)
        implicitHeight: cardContent.implicitHeight + 56 * root.s
        height: implicitHeight
        radius: 28 * root.s
        color: MeoTheme.surface
        border.width: Math.max(1, 1 * root.s)
        border.color: Qt.rgba(MeoTheme.outlineVariant.r, MeoTheme.outlineVariant.g, MeoTheme.outlineVariant.b, 0.65)

        // Prevent clicks inside the card from dismissing via the backdrop
        MouseArea {
            anchors.fill: parent
        }

        opacity: 0
        scale: MeoTheme.reduceMotion ? 1.0 : 0.94
        Component.onCompleted: {
            card.opacity = 1
            card.scale = 1.0
        }
        Behavior on opacity { NumberAnimation { duration: MeoTheme.motionDurationShort4; easing.type: Easing.BezierSpline; easing.bezierCurve: MeoTheme.motionEasingEmphasizedDecelerate } }
        Behavior on scale { NumberAnimation { duration: MeoTheme.motionDurationShort4; easing.type: Easing.BezierSpline; easing.bezierCurve: MeoTheme.motionEasingEmphasizedDecelerate } }

        ColumnLayout {
            id: cardContent
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: 28 * root.s
            anchors.rightMargin: 28 * root.s
            spacing: 20 * root.s

            // Header: emblem + title + contextual subtitle
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8 * root.s

                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    width: 48 * root.s
                    height: 48 * root.s
                    radius: 16 * root.s
                    color: MeoTheme.surfaceContainerHigh

                    Image {
                        anchors.centerIn: parent
                        source: "file:///usr/share/pixmaps/meoarch-logo.svg"
                        width: 28 * root.s
                        height: 28 * root.s
                        fillMode: Image.PreserveAspectFit
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: root.requestedTitle
                    color: MeoTheme.contentOnSurface
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    font.family: MeoTheme.typefacePlain
                    font.pixelSize: 22 * root.s
                    font.weight: Font.DemiBold
                    Accessible.name: text
                }

                Text {
                    Layout.fillWidth: true
                    visible: otherSessions.count > 0
                    text: qsTr("%1 other signed-in user(s) may lose unsaved work.").arg(otherSessions.count)
                    color: MeoTheme.error
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    font.family: MeoTheme.typefacePlain
                    font.pixelSize: 13 * root.s
                }

                Text {
                    Layout.fillWidth: true
                    visible: rebootToFirmwareSetup || rebootToBootLoaderMenu || rebootToBootLoaderEntry !== ""
                    text: rebootToFirmwareSetup ? qsTr("The next restart will open firmware settings.")
                          : rebootToBootLoaderMenu ? qsTr("The next restart will open the boot menu.")
                          : qsTr("The next restart will use %1.").arg(rebootToBootLoaderEntry)
                    color: MeoTheme.contentOnSurfaceVariant
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    font.family: MeoTheme.typefacePlain
                    font.pixelSize: 13 * root.s
                }
            }

            // Action tiles row / grid
            GridLayout {
                Layout.fillWidth: true
                columns: Math.max(1, Math.min(4, root.visibleActionCount))
                columnSpacing: 12 * root.s
                rowSpacing: 12 * root.s

                PowerTile {
                    visible: root.showShutdown
                    label: softwareUpdatePending ? qsTr("Update & shut down") : qsTr("Shut down")
                    iconName: "power_settings_new"
                    badgeColor: MeoTheme.errorContainer
                    badgeIconColor: MeoTheme.contentOnErrorContainer
                    hoverColor: Qt.rgba(MeoTheme.errorContainer.r, MeoTheme.errorContainer.g, MeoTheme.errorContainer.b, 0.35)
                    borderHoverColor: Qt.rgba(MeoTheme.error.r, MeoTheme.error.g, MeoTheme.error.b, 0.5)
                    onTriggered: softwareUpdatePending ? root.haltUpdateRequested() : root.haltRequested()
                }

                PowerTile {
                    visible: root.showRestart
                    label: softwareUpdatePending ? qsTr("Update & restart") : qsTr("Restart")
                    iconName: "restart_alt"
                    badgeColor: MeoTheme.primaryContainer
                    badgeIconColor: MeoTheme.contentOnPrimaryContainer
                    hoverColor: Qt.rgba(MeoTheme.primaryContainer.r, MeoTheme.primaryContainer.g, MeoTheme.primaryContainer.b, 0.45)
                    borderHoverColor: Qt.rgba(MeoTheme.primary.r, MeoTheme.primary.g, MeoTheme.primary.b, 0.5)
                    onTriggered: softwareUpdatePending ? root.rebootUpdateRequested() : root.rebootRequested()
                }

                PowerTile {
                    visible: root.showSleep
                    label: qsTr("Sleep")
                    iconName: "bedtime"
                    badgeColor: MeoTheme.surfaceContainerHighest
                    badgeIconColor: MeoTheme.contentOnSurface
                    onTriggered: root.suspendRequested(2)
                }

                PowerTile {
                    visible: root.showHibernate
                    label: qsTr("Hibernate")
                    iconName: "bedtime"
                    badgeColor: MeoTheme.surfaceContainerHighest
                    badgeIconColor: MeoTheme.contentOnSurface
                    onTriggered: root.suspendRequested(4)
                }

                PowerTile {
                    visible: root.showLogout
                    label: qsTr("Sign out")
                    iconName: "logout"
                    badgeColor: MeoTheme.surfaceContainerHighest
                    badgeIconColor: MeoTheme.contentOnSurface
                    onTriggered: root.logoutRequested()
                }
            }

            // Footer: subtle hint + Cancel pill button
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 12 * root.s

                MeoButton {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 160 * root.s
                    text: qsTr("Cancel")
                    type: "tonal"
                    icon.name: "close"
                    Accessible.name: qsTr("Cancel power or session action")
                    onClicked: root.cancelRequested()
                }

                Text {
                    Layout.fillWidth: true
                    text: qsTr("Applications with unsaved work may ask you before closing.")
                    color: MeoTheme.contentOnSurfaceVariant
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    font.family: MeoTheme.typefacePlain
                    font.pixelSize: 12 * root.s
                }
            }
        }
    }
}
