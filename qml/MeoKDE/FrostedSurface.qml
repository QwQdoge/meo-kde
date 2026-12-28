import QtQuick
import MeoUI 1.0
import Meo.System 1.0 as MeoSystem

MeoMotionSurface {
    id: root

    property color baseColor: MeoTheme.surfaceContainer
    // Pixel-style frosted translucency paired with KWin Gaussian blur (DialogBlur).
    // When SurfaceTransparency is disabled in meo-shellrc, falls back to solid.
    property real translucentOpacity: MeoTheme.isDarkMode ? 0.76 : 0.78
    readonly property real resolvedSurfaceAlpha: MeoSystem.ShellAppearance.transparency
                                                 ? MeoTheme.surfaceAlpha(translucentOpacity) : 1.0
    surfaceStyle: MeoSystem.ShellAppearance.transparency ? "translucent" : "theme"
    surfaceOpacity: translucentOpacity

    radius: ShellMetrics.radiusPopup
    color: baseColor
    elevation: 3
    showOutline: false
}
