import QtQuick
import Meo.System 1.0 as MeoSystem

// Asks the compositor to apply Gaussian blur + subtle frosted contrast behind
// a rounded Meo popup (or a list of floating card rects inside a transparent
// popup), when SurfaceBlur is enabled in meo-shellrc.
MeoSystem.WindowBlur {
    id: root

    required property var dialog
    property var customRects: []

    window: dialog
    enabled: MeoSystem.ShellAppearance.blur
    radius: ShellMetrics.radiusPopup
    rects: customRects && customRects.length > 0 ? customRects : []
    rect: {
        if (!dialog)
            return Qt.rect(0, 0, 0, 0)
        if (dialog.mainItem && dialog.mainItem.width > 2 && dialog.mainItem.height > 2)
            return Qt.rect(dialog.mainItem.x, dialog.mainItem.y,
                           dialog.mainItem.width, dialog.mainItem.height)
        return Qt.rect(0, 0, dialog.width, dialog.height)
    }
}
