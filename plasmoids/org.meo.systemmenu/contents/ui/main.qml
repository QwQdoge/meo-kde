import QtQuick
import QtQuick.Window
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.taskmanager as TaskManager
import org.kde.kirigami as Kirigami
import MeoUI 1.0
import MeoKDE 1.0
import Meo.System 1.0

PlasmoidItem {
    id: root
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    preferredRepresentation: compactRepresentation
    switchWidth: 0
    switchHeight: 0
    Layout.minimumWidth: 32 * MeoTheme.globalScale
    Layout.preferredWidth: Layout.minimumWidth
    Layout.maximumWidth: Layout.minimumWidth
    Layout.minimumHeight: ShellMetrics.topBarHeight
    Layout.preferredHeight: ShellMetrics.topBarHeight
    Layout.maximumHeight: ShellMetrics.topBarHeight
    Layout.alignment: Qt.AlignVCenter
    Component.onCompleted: MeoShellTheme.sync()

    // Use this panel's output and the current activity/desktop. A fullscreen
    // window on another monitor must not blacken the desktop's top bar.
    TaskManager.VirtualDesktopInfo { id: desktops }
    TaskManager.ActivityInfo { id: activities }
    TaskManager.TasksModel {
        id: windows
        filterByScreen: true
        screenGeometry: root.screenGeometry
        filterByVirtualDesktop: true
        virtualDesktop: desktops.currentDesktop
        filterByActivity: true
        activity: activities.currentActivity
        filterHidden: true
        groupMode: TaskManager.TasksModel.GroupDisabled
    }
    property int revision: 0
    readonly property bool covered: {
        revision
        for (let row = 0; row < windows.count; ++row) {
            const index = windows.index(row, 0)
            if (!windows.data(index, TaskManager.AbstractTasksModel.IsMinimized)
                    && (windows.data(index, TaskManager.AbstractTasksModel.IsFullScreen)
                        || windows.data(index, TaskManager.AbstractTasksModel.IsMaximized)))
                return true
        }
        return false
    }
    Connections {
        target: windows
        function onDataChanged() { root.revision++ }
        function onRowsInserted() { root.revision++ }
        function onRowsRemoved() { root.revision++ }
        function onModelReset() { root.revision++ }
    }
    // Leave the desktop visible through the entire panel; the window clear
    // color supplies the solid surface when a window covers this output.
    Binding {
        target: Plasmoid.containment
        property: "backgroundHints"
        value: PlasmaCore.Types.NoBackground
        restoreMode: Binding.RestoreBindingOrValue
    }
    // While a window covers the output the bar turns into a solid KDE panel
    // color that follows light/dark: KDE's usual white in light mode, KDE's
    // dark panel gray in dark mode. Otherwise it stays clear over the wallpaper.
    readonly property color coveredColor: MeoTheme.surfaceContainer
    Binding {
        target: root.Window.window
        property: "color"
        value: root.covered ? root.coveredColor : "transparent"
        restoreMode: Binding.RestoreBindingOrValue
    }
    compactRepresentation: Item {
        implicitWidth: 32 * MeoTheme.globalScale
        implicitHeight: ShellMetrics.topBarHeight

        MeoIconButton {
            anchors.centerIn: parent
            width: 28 * MeoTheme.globalScale
            height: ShellMetrics.topBarItemHeight
            type: "standard"
            size: "xs"
            contentItem: Kirigami.Icon {
                source: "meoarch-logo"
                implicitWidth: ShellMetrics.topBarIconSize
                implicitHeight: implicitWidth
            }
            Accessible.name: MeoI18n.translator.i18n("System menu")
            onClicked: popup.visible = !popup.visible
        }
    }
    fullRepresentation: Item { implicitWidth: 1; implicitHeight: 1 }
    PlasmaCore.Dialog {
        id: popup
        type: PlasmaCore.Dialog.PopupMenu
        flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
        location: PlasmaCore.Types.TopEdge
        visualParent: root.compactRepresentationItem
        backgroundHints: PlasmaCore.Dialog.NoBackground
        hideOnWindowDeactivate: true
        mainItem: Loader {
            active: popup.visible
            width: item ? item.implicitWidth : 1
            height: item ? item.implicitHeight : 1
            sourceComponent: MeoCard {
                id: menuCard
                function close() { popup.visible = false }
                type: "filled"
                padding: MeoTheme.space16
                Layout.minimumWidth: 264 * MeoTheme.globalScale
                implicitWidth: 264 * MeoTheme.globalScale
                implicitHeight: menuContent.implicitHeight + 2 * padding
                contentItem: ColumnLayout {
                    id: menuContent
                    spacing: MeoTheme.space8
                    MeoText { text: MeoI18n.translator.i18n("MeoArch"); typeRole: "title"; typeSize: "medium" }
                    MeoButton {
                        type: "tonal"
                        text: MeoI18n.translator.i18n("About this system")
                        icon.name: "info"
                        Layout.fillWidth: true
                        onClicked: { if (Platform.openSystemAbout()) popup.visible = false }
                    }
                    MeoButton {
                        type: "tonal"
                        text: MeoI18n.translator.i18n("Task manager")
                        icon.name: "monitoring"
                        Layout.fillWidth: true
                        onClicked: { if (Platform.openTaskManager()) popup.visible = false }
                    }
                    MeoButton {
                        type: "tonal"
                        text: MeoI18n.translator.i18n("Meo AI")
                        icon.name: "auto_awesome"
                        Layout.fillWidth: true
                        onClicked: { Qt.openUrlExternally("meoai://open"); popup.visible = false }
                    }
                    MeoButton {
                        type: "tonal"
                        text: MeoI18n.translator.i18n("Lock screen")
                        icon.name: "lock"
                        Layout.fillWidth: true
                        onClicked: { Platform.lockScreen(); popup.visible = false }
                    }
                    MeoButton {
                        id: power
                        type: "tonal"
                        text: MeoI18n.translator.i18n("Power and session")
                        icon.name: "power_settings_new"
                        Layout.fillWidth: true
                        onClicked: { popup.visible = false; powerDialog.open() }
                    }
                    MeoText { text: Platform.lastError; visible: text.length > 0; color: MeoTheme.error; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                }
            }
        }
    }
    PowerSessionDialog { id: powerDialog }
}
