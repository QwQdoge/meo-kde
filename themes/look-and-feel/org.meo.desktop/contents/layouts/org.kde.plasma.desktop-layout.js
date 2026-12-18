// Meo Desktop Plasma Layout Specification
// KDE owns tasks, global menus and StatusNotifier integrations. MeoUI supplies
// the system menu, compact status controls and paired launcher/search surface.
var topPanel = new Panel
topPanel.location = "top"
// Keep the initial panel aligned with the compact Meo status controls. Plasma
// adds its own framing around this value, so the former 40 px request produced
// an unnecessarily tall top bar on a 1x output.
topPanel.height = 32
topPanel.floating = false
topPanel.hiding = "none"
topPanel.currentConfigGroup = ["MeoShell"]
topPanel.writeConfig("Managed", true)
topPanel.writeConfig("Role", "top")

topPanel.addWidget("org.meo.systemmenu")
topPanel.addWidget("org.kde.plasma.appmenu")
topPanel.addWidget("org.kde.plasma.panelspacer")
// Preserve KDE's native StatusNotifier application icons and auxiliary tray
// applets. Meo owns network/audio/power and notification controls, so omit
// those duplicate compact representations from the tray's requested items.
var systemTray = topPanel.addWidget("org.kde.plasma.systemtray")
systemTray.currentConfigGroup = ["General"]
systemTray.writeConfig("extraItems", "org.kde.plasma.vault,org.kde.plasma.cameraindicator,org.kde.plasma.clipboard,org.kde.plasma.devicenotifier,org.kde.plasma.manage-inputmethod,org.kde.plasma.keyboardindicator,org.kde.plasma.weather,org.kde.kscreen,org.kde.plasma.keyboardlayout,org.kde.plasma.printmanager")
systemTray.writeConfig("hiddenItems", "org.kde.plasma.devicenotifier,org.kde.plasma.networkmanagement,org.kde.plasma.bluetooth,org.kde.plasma.volume,org.kde.plasma.battery,org.kde.plasma.brightness,org.kde.plasma.mediacontroller,org.kde.plasma.notifications")
systemTray.reloadConfig()
var quickSettings = topPanel.addWidget("org.meo.topbar")
quickSettings.currentConfigGroup = ["Appearance"]
quickSettings.writeConfig("textScalePercent", 100)
quickSettings.writeConfig("showNetwork", true)
quickSettings.writeConfig("showBluetooth", true)
quickSettings.writeConfig("showVolume", true)
quickSettings.writeConfig("batteryDisplay", 2)
quickSettings.writeConfig("showDate", true)
quickSettings.writeConfig("showNotifications", true)
quickSettings.writeConfig("use24HourClock", true)
quickSettings.writeConfig("quickTileVisibility", "wifi,bluetooth,focus,nightLight,darkTheme,keepAwake,powerMode,microphone,audioDevices,display,screenshot")
quickSettings.writeConfig("quickTileDensity", "comfortable")
quickSettings.globalShortcut = "Meta+A"
quickSettings.reloadConfig()
// Notifications and the clock are one combined applet at the far right of the
// top bar, so they share a single target and one popup.
var timeNotifications = topPanel.addWidget("org.meo.time-notifications")
timeNotifications.currentConfigGroup = ["Appearance"]
timeNotifications.writeConfig("showDate", true)
timeNotifications.writeConfig("clockFormat", "24h")
timeNotifications.reloadConfig()
timeNotifications.globalShortcut = "Meta+N"

// Full-width Material shelf with centered controls and KDE-owned tasks.
var shelf = new Panel
shelf.location = "bottom"
shelf.height = 48
shelf.floating = false
shelf.hiding = "none"
shelf.lengthMode = "fill"
shelf.alignment = "center"
shelf.currentConfigGroup = ["MeoShell"]
shelf.writeConfig("Managed", true)
shelf.writeConfig("Role", "dock")
shelf.addWidget("org.kde.plasma.panelspacer")
var launcher = shelf.addWidget("org.meo.shelf")
// Plasma owns the Meta action and finds this applet through launchermenu.
// Avoid registering a second competing Meta shortcut on the widget.
launcher.globalShortcut = ""
var tasks = shelf.addWidget("org.kde.plasma.icontasks")
tasks.currentConfigGroup = ["General"]
tasks.writeConfig("fill", false)
var defaultLaunchers = ["org.meo.settings.desktop", "org.meo.OmniStore.desktop", "org.kde.dolphin.desktop"]
var pinnedLaunchers = []
for (var j = 0; j < defaultLaunchers.length; ++j) {
    var desktopId = defaultLaunchers[j]
    if (typeof applicationExists !== "function" || applicationExists(desktopId)) {
        pinnedLaunchers.push("applications:" + desktopId)
    }
}
tasks.writeConfig("launchers", pinnedLaunchers.join(","))
tasks.reloadConfig()
shelf.addWidget("org.kde.plasma.panelspacer")

// Wallpaper setup
var existingDesktops = desktopsForActivity(currentActivity())
for (var i = 0; i < existingDesktops.length; ++i) {
    // No desktop button: the Meo widget browser opens from the desktop
    // right-click / Edit Mode "Add Widgets" action (org.meo.shell views).
    existingDesktops[i].wallpaperPlugin = "org.kde.image"
    existingDesktops[i].currentConfigGroup = ["Wallpaper", "org.kde.image", "General"]
    existingDesktops[i].writeConfig("Image", "file:///usr/share/wallpapers/MeoArch/meoarch_default.jpg")
    existingDesktops[i].writeConfig("FillMode", "2")
}
