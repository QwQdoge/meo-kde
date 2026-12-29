import QtQuick
import org.kde.plasma.core as PlasmaCore
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import MeoUI 1.0
import MeoKDE 1.0

Item {
    id: root

    // Plasma reserves the dialog frame padding around the applet content and
    // paints its themed popup background there, which reads as a thin frame
    // around the rounded Meo panel. The window has no "no background" hint, so
    // the Meo surface bleeds over exactly that padding instead.
    readonly property real popupPadding: 0

    property string tileOrder: "wifi,bluetooth,darkTheme,nightLight,focus,keepAwake,powerMode,microphone,audioDevices,display,screenshot"
    property string tileSizes: "wifi:2,bluetooth:2,darkTheme:2,nightLight:2,focus:1,keepAwake:1,powerMode:1,microphone:1,audioDevices:2,display:1,screenshot:1"
    property string tileVisibility: "wifi,bluetooth,darkTheme,nightLight,focus,keepAwake,powerMode,microphone,audioDevices,display,screenshot"
    property string tileDensity: "comfortable"
    property bool revealActive: true
    signal tileLayoutChanged(string order, string sizes, string visibility, string density)

    function prepareToClose() {
        if (stack.currentItem && stack.currentItem.prepareToClose)
            stack.currentItem.prepareToClose()
        if (stack.depth > 1)
            stack.pop(null, QQC2.StackView.Immediate)
        if (stack.currentItem && stack.currentItem.prepareToClose)
            stack.currentItem.prepareToClose()
        powerMenu.close()
    }

    implicitWidth: ShellMetrics.quickSettingsWidth
    implicitHeight: ShellMetrics.quickSettingsHeight
    Layout.minimumWidth: 280 * MeoTheme.globalScale
    Layout.minimumHeight: 360 * MeoTheme.globalScale
    Layout.preferredHeight: implicitHeight
    Layout.maximumHeight: implicitHeight

    MeoRevealMotion {
        id: revealMotion
        active: root.revealActive
        animateOnCompleted: true
        motionProfile: "pixel"
        speed: "default"
        // A top-right anchored popout starts slightly toward its trigger and
        // resolves on the shared 2D spring. The primitive, not this shell
        // surface, owns the actual motion physics.
        closedOffsetX: MeoMotion.popupOffset(motionProfile) * 0.5 * MeoTheme.globalScale
        closedOffsetY: -MeoMotion.popupOffset(motionProfile) * MeoTheme.globalScale
    }

    transform: [
        Translate {
            x: revealMotion.resolvedOffsetX
            y: revealMotion.resolvedOffsetY
        },
        Scale {
            origin.x: root.width
            origin.y: 0
            xScale: revealMotion.resolvedScale
            yScale: revealMotion.resolvedScale
        }
    ]

    FrostedSurface {
        anchors.fill: parent
        anchors.margins: 0
        baseColor: MeoTheme.surfaceContainerLow
        elevation: 0

        QQC2.StackView {
            id: stack
            anchors.fill: parent
            // Compensate for the bleed so the page inset stays exactly
            // ShellMetrics.popupContentMargin from the item bounds.
            anchors.margins: ShellMetrics.popupContentMargin
            clip: true
            initialItem: QuickSettingsHome {
                tileOrder: root.tileOrder
                tileSizes: root.tileSizes
                tileVisibility: root.tileVisibility
                tileDensity: root.tileDensity
                onTileLayoutChanged: function(order, sizes, visibility, density) {
                    root.tileLayoutChanged(order, sizes, visibility, density)
                }
                onWifiDetailsRequested: stack.push(wifiPageComponent)
                onBluetoothDetailsRequested: stack.push(bluetoothPageComponent)
                onAudioDetailsRequested: stack.push(audioPageComponent)
                onPowerDetailsRequested: stack.push(powerPageComponent)
                onPowerRequested: powerMenu.open()
                onEditRequested: stack.push(editorPageComponent, {
                                                "tileOrder": root.tileOrder,
                                                "tileSizes": root.tileSizes,
                                                "tileVisibility": root.tileVisibility,
                                                "tileDensity": root.tileDensity
                                            })
            }
            pushEnter: Transition {
                NumberAnimation {
                    property: "x"
                    from: MeoTheme.reduceMotion ? 0 : MeoMotion.pageOffset("pixel") * MeoTheme.globalScale
                    to: 0
                    duration: MeoTheme.motionDurationPage
                    easing.type: Easing.BezierSpline; easing.bezierCurve: MeoTheme.motionEasingSpringSubtle
                }
                NumberAnimation {
                    property: "opacity"
                    from: MeoTheme.reduceMotion ? 1 : 0
                    to: 1
                    duration: MeoTheme.motionDurationPage
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: MeoTheme.motionEasingStandard
                }
            }
            pushExit: Transition {
                NumberAnimation {
                    property: "x"
                    from: 0
                    to: MeoTheme.reduceMotion ? 0 : -MeoMotion.pageOffset("pixel") * 0.5 * MeoTheme.globalScale
                    duration: MeoTheme.motionDurationPage
                    easing.type: Easing.BezierSpline; easing.bezierCurve: MeoTheme.motionEasingSpringSubtle
                }
                NumberAnimation {
                    property: "opacity"
                    from: 1
                    to: MeoTheme.reduceMotion ? 1 : 0
                    duration: MeoTheme.motionDurationPage
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: MeoTheme.motionEasingStandard
                }
            }
            popEnter: Transition {
                NumberAnimation {
                    property: "x"
                    from: MeoTheme.reduceMotion ? 0 : -MeoMotion.pageOffset("pixel") * 0.5 * MeoTheme.globalScale
                    to: 0
                    duration: MeoTheme.motionDurationPage
                    easing.type: Easing.BezierSpline; easing.bezierCurve: MeoTheme.motionEasingSpringSubtle
                }
                NumberAnimation {
                    property: "opacity"
                    from: MeoTheme.reduceMotion ? 1 : 0
                    to: 1
                    duration: MeoTheme.motionDurationPage
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: MeoTheme.motionEasingStandard
                }
            }
            popExit: Transition {
                NumberAnimation {
                    property: "x"
                    from: 0
                    to: MeoTheme.reduceMotion ? 0 : MeoMotion.pageOffset("pixel") * MeoTheme.globalScale
                    duration: MeoTheme.motionDurationPage
                    easing.type: Easing.BezierSpline; easing.bezierCurve: MeoTheme.motionEasingSpringSubtle
                }
                NumberAnimation {
                    property: "opacity"
                    from: 1
                    to: MeoTheme.reduceMotion ? 1 : 0
                    duration: MeoTheme.motionDurationPage
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: MeoTheme.motionEasingStandard
                }
            }
        }
    }

    Component { id: wifiPageComponent; WifiPage { onBackRequested: stack.pop() } }
    Component { id: bluetoothPageComponent; BluetoothPage { onBackRequested: stack.pop() } }
    Component { id: audioPageComponent; AudioPage { onBackRequested: stack.pop() } }
    Component {
        id: powerPageComponent
        PowerPage {
            onBackRequested: stack.pop()
            onPerformanceRequested: stack.push(performancePageComponent)
        }
    }
    Component {
        id: performancePageComponent
        PerformanceManager { initialPage: 1; onCloseRequested: stack.pop() }
    }
    Component {
        id: editorPageComponent

        QuickSettingsEditor {
            onTileLayoutChanged: function(order, sizes, visibility, density) {
                root.tileOrder = order
                root.tileSizes = sizes
                root.tileVisibility = visibility
                root.tileDensity = density
                root.tileLayoutChanged(order, sizes, visibility, density)
            }
            onBackRequested: {
                prepareToClose()
                stack.pop()
            }
        }
    }

    SessionMenu {
        id: powerMenu
        x: Math.max(0, root.width - width - ShellMetrics.popupContentMargin)
        y: Math.max(0, root.height - height - ShellMetrics.popupContentMargin)
    }
}
