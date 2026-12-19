import QtQuick
import MeoUI

// Plasma owns the startup stages. This theme is deliberately visual only: it
// never claims that a service or account is ready before Plasma reaches it.
// Motion follows Chromebook OS / Material 3 Expressive: a gentle centered
// entrance followed by an outward fade-and-settle as Plasma reaches stage 4+,
// leaving the clear wallpaper ready for KWin's login transition.
Rectangle {
    id: root
    color: MeoTheme.surface
    property int stage: 0
    property real entranceProgress: MeoTheme.reduceMotion ? 1.0 : 0.0
    readonly property bool exiting: stage >= 4
    property real exitProgress: exiting ? 1.0 : 0.0

    NumberAnimation on entranceProgress {
        running: !MeoTheme.reduceMotion
        from: 0.0
        to: 1.0
        duration: MeoTheme.motionDurationMedium2
        easing.type: Easing.BezierSpline
        easing.bezierCurve: MeoTheme.motionEasingEmphasizedDecelerate
    }

    Behavior on exitProgress {
        NumberAnimation {
            duration: MeoTheme.reduceMotion ? 0 : MeoTheme.motionDurationMedium1
            easing.type: Easing.BezierSpline
            easing.bezierCurve: MeoTheme.motionEasingEmphasizedAccelerate
        }
    }

    Image {
        anchors.fill: parent
        source: "file:///usr/share/wallpapers/MeoArch/meoarch_default.jpg"
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        scale: MeoTheme.reduceMotion ? 1.0 : 1.03 - root.entranceProgress * 0.03
    }

    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(MeoTheme.scrim.r, MeoTheme.scrim.g, MeoTheme.scrim.b,
                       0.22 * root.entranceProgress * (1.0 - root.exitProgress))
    }

    Column {
        anchors.centerIn: parent
        spacing: 18 * MeoTheme.globalScale
        opacity: root.entranceProgress * (1.0 - root.exitProgress)
        scale: MeoTheme.reduceMotion
               ? 1.0
               : (0.94 + root.entranceProgress * 0.06) * (1.0 + root.exitProgress * 0.05)
        transform: Translate {
            y: MeoTheme.reduceMotion
               ? 0
               : (1.0 - root.entranceProgress) * 18 * MeoTheme.globalScale
                 - root.exitProgress * 14 * MeoTheme.globalScale
        }

        Image {
            anchors.horizontalCenter: parent.horizontalCenter
            source: "file:///usr/share/pixmaps/meoarch-logo.svg"
            width: 192 * MeoTheme.globalScale
            height: 72 * MeoTheme.globalScale
            fillMode: Image.PreserveAspectFit
            asynchronous: true
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Preparing your desktop")
            color: MeoTheme.contentOnSurface
            font.family: MeoTheme.typefacePlain
            font.pixelSize: MeoTheme.titleLarge.size * MeoTheme.globalScale
            Accessible.name: text
        }

        MeoLoadingIndicator {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 44 * MeoTheme.globalScale
            height: width
            running: root.stage < 5 && !root.exiting
            indeterminate: true
            color: MeoTheme.primary
        }
    }
}
