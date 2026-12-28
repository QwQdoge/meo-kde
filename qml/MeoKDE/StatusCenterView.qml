import QtQuick
import QtQuick.Layouts
import MeoUI 1.0
import MeoKDE 1.0
import Meo.System 1.0 as MeoSystem

Item {
    id: root
    property var notifications: null
    property date currentDateTime: new Date()
    property string centerMode: "timeNotifications"
    property string clockFormat: "system"
    property bool showSeconds: false
    property bool showDate: true
    property bool showJobs: true
    property bool showHistory: true
    property string notificationView: "cards"
    property string notificationPreview: "full"
    property string density: "comfortable"
    property string surfaceStyle: "theme"
    property int surfaceOpacityPercent: 100
    property bool showWeekNumbers: false
    property bool showSecondaryCalendar: true
    property string defaultPage: "notifications"
    property bool revealActive: true
    readonly property bool showCalendar: centerMode === "timeCalendar" || centerMode === "timeCalendarNotifications" || centerMode === ""
    readonly property bool use24Hour: clockFormat === "24h" || (clockFormat === "system" && Qt.locale().timeFormat(Locale.ShortFormat).indexOf("AP") < 0)
    readonly property real shadowInset: 12 * MeoTheme.globalScale

    // Per-card blur regions in window coordinates so KWin Gaussian-blurs ONLY
    // behind each floating card while keeping the gaps transparent.
    readonly property var blurRects: {
        if (root.showCalendar)
            return []
        const list = []
        if (fixedTimeCard.visible && fixedTimeCard.width > 2 && fixedTimeCard.height > 2) {
            const p = fixedTimeCard.mapToItem(root, 0, 0)
            list.push({
                x: p.x, y: p.y,
                width: fixedTimeCard.width, height: fixedTimeCard.height,
                radius: fixedTimeCard.radius
            })
        }
        if (notifArea.visible && notifArea.width > 2 && notifArea.height > 2) {
            const p2 = notifArea.mapToItem(root, 0, 0)
            const headerH = 52 * MeoTheme.globalScale
            list.push({
                x: p2.x, y: p2.y,
                width: notifArea.width, height: headerH,
                radius: ShellMetrics.radiusLarge
            })
            const cardsY = p2.y + headerH + MeoTheme.space8
            const availH = Math.max(0, notifArea.height - headerH - MeoTheme.space8)
            const cardsH = Math.min(availH,
                                    Math.max(184 * MeoTheme.globalScale, notifArea.renderedHeight))
            if (cardsH > 2) {
                list.push({
                    x: p2.x, y: cardsY,
                    width: notifArea.width, height: cardsH,
                    radius: ShellMetrics.radiusLarge
                })
            }
        }
        return list
    }

    implicitWidth: 420 * MeoTheme.globalScale
    implicitHeight: 580 * MeoTheme.globalScale
    Layout.minimumWidth: implicitWidth
    Layout.maximumWidth: implicitWidth
    Layout.minimumHeight: implicitHeight
    Layout.maximumHeight: implicitHeight

    Loader {
        anchors.fill: parent
        active: root.showCalendar
        source: "OriginalStatusCenterView.qml"
        onLoaded: {
            for (const key of ["notifications", "currentDateTime", "centerMode", "clockFormat", "showSeconds", "showDate", "showJobs", "showHistory", "showWeekNumbers", "showSecondaryCalendar"])
                item[key] = Qt.binding(function() { return root[key] })
        }
    }

    // No outer background box: each card floats with Pixel-style frosted glass,
    // KWin Gaussian blur, and soft elevation shadows.
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: root.shadowInset
        spacing: MeoTheme.space12
        visible: !root.showCalendar

        FrostedSurface {
            id: fixedTimeCard
            objectName: "fixedTimeCard"
            visible: root.centerMode !== "notificationsOnly"
            Layout.fillWidth: true
            Layout.preferredHeight: 112 * MeoTheme.globalScale
            radius: MeoTheme.shapeExtraLarge
            baseColor: MeoTheme.surfaceContainerLow
            translucentOpacity: MeoTheme.isDarkMode ? 0.62 : 0.68
            elevation: 3

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: MeoTheme.space24
                spacing: MeoTheme.space4
                MeoText {
                    text: Qt.formatTime(root.currentDateTime, root.use24Hour ? (root.showSeconds ? "hh:mm:ss" : "hh:mm") : "h:mm AP")
                    typeRole: "title"; typeSize: "large"
                    font.pixelSize: MeoTheme.displaySmall.size * MeoTheme.globalScale * MeoTheme.fontScale
                    lineHeight: MeoTheme.displaySmall.lineHeight * MeoTheme.globalScale * MeoTheme.fontScale
                    lineHeightMode: Text.FixedHeight
                    color: MeoTheme.contentOnSurface
                }
                MeoText {
                    text: Qt.formatDate(root.currentDateTime, Qt.locale().dateFormat(Locale.LongFormat))
                    visible: root.showDate
                    typeRole: "body"; typeSize: "medium"
                    color: MeoTheme.contentOnSurfaceVariant
                }
            }
        }

        NotificationCenterView {
            id: notifArea
            objectName: "scrollableNotifications"
            Layout.fillWidth: true
            Layout.fillHeight: true
            notifications: root.notifications
            currentDateTime: root.currentDateTime
            showTitle: true
            showJobs: root.showJobs
            showHistory: root.showHistory
            notificationView: root.notificationView
            notificationPreview: root.notificationPreview
            density: root.density
            onSettingsRequested: Qt.openUrlExternally("applications:org.meo.settings.notifications.desktop")
        }
    }
}
