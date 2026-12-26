/*
    SPDX-FileCopyrightText: 2026 MeoArch contributors
    SPDX-License-Identifier: GPL-2.0-or-later

    Caelestia-faithful Material 3 expressive password pill for KScreenLocker.
    Credential ownership deliberately remains with the parent KScreenLocker binding.
*/

import QtQuick

import MeoUI 1.0

MeoTextField {
    id: field

    property bool fingerprintAvailable: false
    property bool smartcardAvailable: false
    property string accessibleLabel: qsTr("Password")
    readonly property bool hasInput: text.length > 0
    readonly property var shapeQueue: {
        const shapes = [
            "Slanted", "Arch", "Fan", "Arrow", "SemiCircle", "Triangle",
            "Diamond", "ClamShell", "Pentagon", "Gem", "Sunny",
            "VerySunny", "Cookie4Sided", "Ghostish", "SoftBurst"
        ];
        for (let i = shapes.length - 1; i > 0; i--) {
            const j = Math.floor(Math.random() * (i + 1));
            const tmp = shapes[i];
            shapes[i] = shapes[j];
            shapes[j] = tmp;
        }
        return shapes;
    }
    readonly property real charBaseSize: 16 * MeoTheme.globalScale
    readonly property real emptyFieldWidth: 304 * MeoTheme.globalScale
    readonly property real filledFieldWidth: Math.min(480 * MeoTheme.globalScale,
                                                       Math.max(360 * MeoTheme.globalScale,
                                                                parent ? parent.width * 0.8
                                                                       : 480 * MeoTheme.globalScale))
    property real submitMorphProgress: hasInput ? 1.0 : 0.0
    property alias unlockButton: submitButton

    signal unlockRequested()

    implicitWidth: hasInput ? filledFieldWidth : emptyFieldWidth

    Behavior on implicitWidth {
        enabled: !MeoTheme.reduceMotion
        NumberAnimation {
            duration: 200
            easing.type: Easing.BezierSpline
            easing.bezierCurve: MeoTheme.motionEasingEmphasizedDecelerate
        }
    }

    Behavior on submitMorphProgress {
        enabled: !MeoTheme.reduceMotion
        NumberAnimation {
            duration: 200
            easing.type: Easing.BezierSpline
            easing.bezierCurve: MeoTheme.motionEasingEmphasized
        }
    }

    implicitHeight: 64 * MeoTheme.globalScale
    leftPadding: 64 * MeoTheme.globalScale
    rightPadding: 64 * MeoTheme.globalScale
    verticalAlignment: TextInput.AlignVCenter
    selectByMouse: true
    cursorVisible: visible && (passwordVisible || !hasInput)
    echoMode: passwordVisible ? TextInput.Normal : TextInput.Password
    color: passwordVisible ? MeoTheme.contentOnSurface : "transparent"
    font.family: MeoTheme.typefacePlain
    font.pixelSize: MeoTheme.bodyLarge.size * MeoTheme.globalScale
    font.weight: MeoTheme.bodyLarge.weight
    placeholderTextColor: MeoTheme.contentOnSurfaceVariant
    selectionColor: Qt.rgba(MeoTheme.primary.r, MeoTheme.primary.g, MeoTheme.primary.b, 0.28)
    selectedTextColor: passwordVisible ? MeoTheme.contentOnSurface : "transparent"

    Accessible.name: accessibleLabel
    Accessible.description: qsTr("Enter your password to unlock")

    onAccepted: {
        if (hasInput)
            unlockRequested()
    }

    background: Rectangle {
        radius: height / 2
        color: MeoTheme.surfaceContainer
        border.width: field.activeFocus ? 2 * MeoTheme.globalScale : MeoTheme.strokeWidthThin
        border.color: field.activeFocus ? MeoTheme.primary : MeoTheme.outlineVariant

        Behavior on border.color {
            enabled: !MeoTheme.reduceMotion
            ColorAnimation {
                duration: 150
                easing.type: Easing.BezierSpline
                easing.bezierCurve: MeoTheme.motionEasingStandard
            }
        }
    }

    MeoIcon {
        anchors.left: parent.left
        anchors.leftMargin: 20 * MeoTheme.globalScale
        anchors.verticalCenter: parent.verticalCenter
        visible: !field.hasInput
        icon: field.fingerprintAvailable ? "fingerprint"
              : field.smartcardAvailable ? "badge"
              : "lock"
        size: 22 * MeoTheme.globalScale
        color: field.fingerprintAvailable || field.smartcardAvailable
               ? MeoTheme.secondary : MeoTheme.contentOnSurfaceVariant
        Accessible.ignored: true
    }

    MeoIconButton {
        anchors.left: parent.left
        anchors.leftMargin: MeoTheme.space8
        anchors.verticalCenter: parent.verticalCenter
        visible: field.hasInput
        type: "standard"
        size: "s"
        icon.name: field.passwordVisible ? "visibility_off" : "visibility"
        Accessible.name: field.passwordVisible ? qsTr("Hide password") : qsTr("Show password")
        onClicked: field.passwordVisible = !field.passwordVisible
    }

    // Caelestia-style expressive character mask:
    // Each typed char pops in as a shuffled M3 shape, holds 180ms, then morphs into a small circle.
    Item {
        id: expressivePasswordMask
        anchors.left: parent.left
        anchors.leftMargin: field.leftPadding
        anchors.right: parent.right
        anchors.rightMargin: field.rightPadding
        anchors.verticalCenter: parent.verticalCenter
        height: Math.max(32 * MeoTheme.globalScale, field.charBaseSize * 1.8)
        visible: field.hasInput && !field.passwordVisible
        clip: true
        Accessible.ignored: true

        ListView {
            id: maskList
            anchors.centerIn: parent
            width: Math.min(parent.width, contentWidth)
            height: parent.height
            orientation: ListView.Horizontal
            spacing: 4 * MeoTheme.globalScale
            interactive: false
            model: field.passwordVisible ? 0 : field.text.length
            contentX: Math.max(0, contentWidth - width)

            delegate: Item {
                id: charItem
                required property int index

                implicitWidth: field.charBaseSize
                implicitHeight: maskList.height
                width: implicitWidth
                height: implicitHeight
                property real morphToCircle: MeoTheme.reduceMotion ? 1.0 : 0.0
                property real shapeScale: MeoTheme.reduceMotion ? (2 / 3) : 1.0

                ListView.onRemove: {
                    if (MeoTheme.reduceMotion)
                        return;
                    initAnim.stop();
                    removeAnim.start();
                }

                SequentialAnimation {
                    id: initAnim
                    running: !MeoTheme.reduceMotion

                    ParallelAnimation {
                        NumberAnimation {
                            target: charItem
                            property: "opacity"
                            from: 0
                            to: 1
                            duration: 130
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: MeoTheme.motionEasingStandard
                        }
                        NumberAnimation {
                            target: charItem
                            property: "scale"
                            from: 0
                            to: 1
                            duration: 190
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: MeoTheme.motionEasingEmphasizedDecelerate
                        }
                        NumberAnimation {
                            target: charItem
                            property: "implicitWidth"
                            from: field.charBaseSize
                            to: field.charBaseSize * 1.3
                            duration: 140
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: MeoTheme.motionEasingStandard
                        }
                    }

                    PauseAnimation {
                        duration: 180
                    }

                    ParallelAnimation {
                        NumberAnimation {
                            target: charItem
                            property: "morphToCircle"
                            to: 1.0
                            duration: 200
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: MeoTheme.motionEasingEmphasized
                        }
                        NumberAnimation {
                            target: charItem
                            property: "shapeScale"
                            to: 2 / 3
                            duration: 200
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: MeoTheme.motionEasingEmphasizedDecelerate
                        }
                        NumberAnimation {
                            target: charItem
                            property: "implicitWidth"
                            to: field.charBaseSize
                            duration: 160
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: MeoTheme.motionEasingStandard
                        }
                    }
                }

                SequentialAnimation {
                    id: removeAnim

                    PropertyAction {
                        target: charItem
                        property: "ListView.delayRemove"
                        value: true
                    }
                    ParallelAnimation {
                        NumberAnimation {
                            target: charItem
                            property: "opacity"
                            to: 0
                            duration: 120
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: MeoTheme.motionEasingStandard
                        }
                        NumberAnimation {
                            target: charItem
                            property: "scale"
                            to: 0.5
                            duration: 120
                            easing.type: Easing.BezierSpline
                            easing.bezierCurve: MeoTheme.motionEasingEmphasizedAccelerate
                        }
                    }
                    PropertyAction {
                        target: charItem
                        property: "ListView.delayRemove"
                        value: false
                    }
                }

                MeoShapeMorph {
                    anchors.centerIn: parent
                    width: field.charBaseSize * 1.5
                    height: width
                    scale: charItem.shapeScale
                    fromShape: field.shapeQueue[charItem.index % field.shapeQueue.length]
                    toShape: "Circle"
                    morphProgress: charItem.morphToCircle
                    color: MeoTheme.contentOnSurface
                }
            }
        }
    }

    MeoButton {
        id: submitButton
        objectName: "meoLockScreenSubmitButton"
        anchors.right: parent.right
        anchors.rightMargin: MeoTheme.space8
        anchors.verticalCenter: parent.verticalCenter
        width: 48 * MeoTheme.globalScale
        height: width
        type: "text"
        size: "m"
        padding: 0
        enabled: field.enabled && field.hasInput
        hoverEnabled: true
        Accessible.name: qsTr("Unlock")
        onClicked: field.unlockRequested()

        background: Item {
            MeoShapeMorph {
                anchors.fill: parent
                anchors.margins: 4 * MeoTheme.globalScale
                fromShape: "Circle"
                toShape: "Arrow"
                morphProgress: field.submitMorphProgress
                rotationAngle: 90
                color: field.hasInput ? MeoTheme.primary : MeoTheme.surfaceContainerHigh
                scale: field.hasInput
                       ? (submitButton.pressed ? 0.60 : submitButton.hovered ? 0.80 : 0.70)
                       : 1.0

                Behavior on scale {
                    enabled: !MeoTheme.reduceMotion
                    NumberAnimation {
                        duration: 160
                        easing.type: Easing.BezierSpline
                        easing.bezierCurve: MeoTheme.motionEasingEmphasizedDecelerate
                    }
                }
            }
        }

        contentItem: MeoIcon {
            anchors.centerIn: parent
            visible: !field.hasInput
            icon: "arrow_forward"
            size: 22 * MeoTheme.globalScale
            color: MeoTheme.contentOnSurfaceVariant
        }
    }
}
