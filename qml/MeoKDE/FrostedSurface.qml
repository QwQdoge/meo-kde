import QtQuick
import MeoUI 1.0
import Meo.System 1.0 as MeoSystem

MeoMotionSurface {
    id: root

    property color baseColor: MeoTheme.surfaceContainer
    // Popups are solid by default. With SurfaceTransparency enabled in
    // meo-shellrc they let a little of what is below show through (and, with
    // SurfaceBlur, the compositor blurs it); see Meo.System.ShellAppearance.
    property real translucentOpacity: MeoTheme.isDarkMode ? 0.76 : 0.78
    // MeoTheme.surfaceAlpha applies the user's transparency level as well.
    readonly property real surfaceOpacity: MeoSystem.ShellAppearance.transparency
                                           ? MeoTheme.surfaceAlpha(translucentOpacity) : 1.0

    surfaceStyle: MeoSystem.ShellAppearance.transparency ? "translucent" : "theme"
    radius: ShellMetrics.radiusPopup
    color: Qt.rgba(baseColor.r, baseColor.g, baseColor.b, surfaceOpacity)
    elevation: 3
    showOutline: false
}
