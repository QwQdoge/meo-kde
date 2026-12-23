> 📚 [MeoArch 主文档 / Master Doc](https://github.com/QwQdoge/MeoArch-os-workspace/blob/main/docs/MEOARCH_MASTER.md)：全部仓库地图、操作手册、Cloudflare 清单、全部文档链接。<!-- meoarch-master -->

# Meo shell configuration

The packaged default layout is owned by the `org.meo.desktop` Look-and-Feel
package. `~/.config/meo-shellrc` is an optional reconciliation profile for an
older layout or for repeatable user customization; it is not a second default
theme. `setup/apply-meo-desktop.sh --apply` creates it on first install without
overwriting an existing profile.

After changing the profile, apply it without restarting Plasma:

```bash
./tools/shell/apply-meo-panel-layout.sh
```

This command is deliberately separate from ordinary theme application. It
changes only the Meo-managed panels, keeps unrelated panels
untouched, keeps exactly one Meo quick-settings applet and one Meo
time/notification applet, and keeps one native System Tray unless it is
explicitly disabled below. Existing tray visibility choices are preserved;
only controls already owned by Meo are removed from its requested compact items.
The helper also verifies the requested top-panel height after Plasma applies
it. If the active desktop theme clamps that value because its panel frame is
too large, it stops with an error instead of reporting a false success; deploy
the matching Meo desktop theme before trying again.

## Panels

```ini
[Panels]
# dual: transparent top bar + full-width Material shelf
# single: top bar only
Mode=dual
# native uses KDE tasks with centered Meo launcher/search actions.
DockImplementation=native
ShowSystemTray=true
# Show the application-provided KDE Global Menu after the system menu.
ShowGlobalMenu=true
# Optional second task manager beside the menu; off because application tray
# icons already appear beside the Meo controls and the bottom Dock owns tasks.
ShowTopAppTasks=false
# Compact top bar; Plasma's panel frame supplies the remaining visual margin.
TopPanelHeight=32
# Low shelf matching the reference desktop; task content stays centered.
DockHeight=48
```

- `Mode` is `dual` or `single`.
- `DockImplementation` accepts `standalone` or `native`. Fresh profiles use
  KDE's native Icons-Only Task Manager in a full-width 48 dp shelf. Expanding
  spacers center the Meo application/search pair and the task icons together.
  Window activation, grouping, previews, menus and drag/drop stay KDE-owned.
  The task manager keeps existing pinned applications during reconciliation.
  The old independent Dock remains an explicit optional implementation.
- `ShowSystemTray` is `true` or `false`. The default is `true` so native
  StatusNotifier application icons, input-method state, clipboard and other
  KDE tray integrations remain available. Meo-owned network, Bluetooth,
  audio, power, media and notification applets are filtered to avoid duplicates.
- The default top-panel order follows the current desktop: **System menu → Global
  Menu → spacer → System Tray → Meo quick settings → Meo notifications-and-clock**.
- `ShowGlobalMenu` is `true` or `false`. It places the active application's
  native KDE Global Menu immediately after the system menu (for example **File**,
  **Edit**, **View**, and **Help**). Those menus remain application/KDE-owned.
  This is separate from the bottom Dock.
- `ShowTopAppTasks` is `true` or `false`. Its default is `false`; enabling it
  adds a second KDE Icons-Only Task Manager beside the Global Menu. The bottom
  Dock remains the primary task manager for pinned launchers, window actions
  and native task behavior.
- `TopPanelHeight` accepts `32`–`96` pixels.
- `DockHeight` accepts `40`–`112` pixels for the native Dock. The standalone
  Dock uses its own MeoUI geometry.
- Existing `~/.config/meo-shellrc` profiles are intentionally preserved. To
  opt an existing desktop into the 48 dp default, set `DockHeight=48` in that
  file and explicitly run the panel-layout helper above; normal theme updates
  never rebuild a user's live panels.

The top panel is transparent on the desktop and a solid KDE panel color (white in light mode, dark gray in dark mode) when a visible window
on its output and current activity/desktop is fullscreen or maximized. Its
system menu reads actual KDE task roles; no timer guesses application state.
The bottom shelf uses the generated dynamic `surfaceContainerLow` role while the
Meo window title bar uses `surfaceContainer`. This produces a subtle tonal
layer boundary instead of an opaque or wallpaper-sampled bar; both roles come
from the same wallpaper HCT scheme and remain consistent across native and
third-party applications. Quick-settings and time controls are transparent at
rest, gain a quiet `surfaceContainerHighest` hover surface, and use
`primaryContainer` only while their popup is open. Bluetooth appears in the
compact status group only while a device is connected, and the notification
glyph appears only when it has unread, job, or Do Not Disturb state to convey.
The controls return through the interruptible M3 Expressive spring when
released. The panel remains a 32 dp translucent surface on the empty desktop.
A per-output attachment
transition that makes the panel opaque at a window join is not yet a runtime
signal; it must be added through a KWin state bridge and must ignore fullscreen,
dialogs, popups, non-active windows, and windows on other outputs.

## Surface transparency and blur

```ini
[Appearance]
SurfaceTransparency=false
SurfaceBlur=false
```

Both are opt-in and off by default (solid Quick Settings popups and a solid
Shelf). Turn the frosted look on from Meo Settings > Appearance > Frosted blur
(which writes these keys to `meo-shellrc`), or set both to `true` by hand.
`SurfaceTransparency=true` lets popups and notification cards show a
little of what is below (88% / 86% opacity in light / dark). `SurfaceBlur=true`
(only effective together with transparency) asks KWin's Blur effect, through
`KWindowEffects`, to blur the area behind the rounded popup, giving a frosted
look: with blur on, the surface tint drops to about 70-74% so only a soft hint of the backdrop shows, and Meo Settings raises KWin's blur strength (`kwinrc` `[Effect-blur]` `BlurStrength`, only when you have not set it yourself) to 10. Neither captures the screen; `Meo.System.ShellAppearance` reads the keys
and follows changes. The top bar is always clear over the wallpaper. The same switch also drives the standalone Dock (blur request and a thinner tint), the notification cards, and native Meo applications: `MeoKDE.AppWindowBlur` asks KWin to blur behind an app window, and `MeoTheme.windowBackground` / `MeoTheme.blurTint()` (MeoUI, bound through `MeoShellTheme`) turn the window and sidebar backgrounds into a thin tint only while blur is on. Plasma's own panels (the bottom Shelf) take their translucency from the Plasma theme and KWin's blur effect, so they benefit from the stronger blur strength but are not changed by this switch.

## Wallpaper-aware foreground

Top-bar text and status glyphs choose black or white from the wallpaper pixels
directly behind each surface, not from the light/dark theme or the wallpaper's
global average. `Meo.System.WallpaperContrast` reads only the configured local
`org.kde.image` wallpaper, keeps a small cached thumbnail plus a per-region
cache, and answers with the WCAG relative luminance of the cropped region using
the image plugin's fill/preserve-aspect mapping. `MeoKDE.PanelForeground` asks
again only when the wallpaper, the surface geometry, the output or the panel
window color changes (coalesced by a 120 ms timer); there is no screen capture
and no per-frame work. Dark glyphs win above relative luminance 0.25. An opaque
panel (the solid bar shown while a window covers the output) is judged by its
own color. When no local image wallpaper is readable, the theme-derived
foreground is kept rather than guessing.

Source/offscreen tests cover the sampling math and the QML wiring; legibility on
light, dark and mixed wallpapers in a real Plasma session, and the panel
window's reported position under Wayland layer-shell, still need runtime
acceptance.

## Window motion

MeoArch enables KWin's built-in `scale` (180 ms, `InScale=0.94`,
`OutScale=0.98`) and `squash` effects by default in `defaults/kwin/kwinrc` so
window open, close, and minimize animations work reliably on Plasma 6.8+.
MeoArch also ships two optional KWin 6 scripted effects—`meo_pop`
(ChromeOS-inspired centered pop entrance `0.90` → `1.0` with a 14 px upward
settle over 260 ms and 160 ms close) and `meo_minimize` (proportional smooth
glide into and out of the Shelf icon over 240/260 ms)—disabled by default
(`meo_popEnabled=false`, `meo_minimizeEnabled=false`). KWin's upstream Scale,
Glide, Fade, Squash, and Magic Lamp effects (and any user-installed KWin
animation effects) remain selectable through Meo Settings without fighting for
the same window. Interactive rebound belongs to Plasma's Dock and Meo panel
controls, not to whole windows, and every path still follows KDE's global
animation duration/reduced-motion preference.

The visual layering and quiet-at-rest interaction were compared against DankMaterialShell commit
`b9365610c89016279d3b06f0be18c9a1bd6927ad` (MIT): Meo reuses the general
Material pattern of dynamic surface-container levels, active tonal capsules,
and edge-aware elevation, but retains Plasma/KWin models and independently
implemented MeoUI controls. KWin 6.7.4's GPL upstream effects remain the actual
window-animation implementation; no DMS or third-party KWin code is vendored.

## Status bar

```ini
[StatusBar]
TextScalePercent=100
ShowNetwork=true
ShowBluetooth=true
ShowVolume=true
# 0 hidden, 1 icon, 2 icon and percentage, 3 detailed state
BatteryDisplay=2
ShowDate=true
ShowNotifications=true
Use24HourClock=true
```

- `TextScalePercent` accepts `75`–`150` and scales Meo status text only.
- The `Show*` entries use `true` or `false`.
- `BatteryDisplay=3` displays the full readable battery state; `2` shows an
  icon plus percentage; `1` shows only the icon; `0` hides it.
- `Use24HourClock=false` enables a local 12-hour clock.

The quick-settings and time/notification applets have separate **Configure**
dialogs. The profile remains preferable when making repeatable or packaged
deployments.

## Control Center

The Quick Settings gear opens **Meo Settings** through the desktop ID
`org.meo.settings.desktop`; it does not switch to another settings shell when
a Meo desktop entry is missing. A packaged Meo desktop must therefore install
Meo Settings as part of the same supported experience.

For a packaged Meo desktop, the package that installs `org.meo.topbar` must
also require the package that installs `meo-settings` and
`/usr/share/applications/org.meo.settings.desktop`. The Settings **Control
Center** page edits the unique active `org.meo.topbar` applet through Plasma
Shell. It persists the applet's `Appearance/quickTileOrder`,
`quickTileSizes`, `quickTileVisibility`, and `quickTileDensity` values, then
reloads that exact applet. It never guesses an applet ID or rewrites Plasma's
configuration file directly.

`quickTileVisibility` defaults to every supported tile, so upgrading preserves
the current surface. `quickTileDensity` accepts `compact`, `comfortable`, or
`spacious`; it affects only the Meo Quick Settings tile presentation.

## Bluetooth from Quick Settings

The Quick Settings Bluetooth tile is the fast path for turning the adapter on
or off, discovery, connecting or disconnecting an already paired device, and
forgetting a paired device. Those actions stay bound to the live BlueZ-backed
Meo system model; opening the full settings page does not substitute a fake
Bluetooth state.

Pairing is intentionally not initiated by tapping an unpaired device in the
compact popup. PIN, passkey, numeric-comparison, and authorization prompts
need the full Bluetooth flow. The row and the Bluetooth page’s settings button
open `org.meo.settings.bluetooth.desktop`, which launches **Meo Settings**
directly on its Bluetooth route. The generic Meo Settings entry remains only
as a compatibility handoff for an incomplete desktop-entry update; it does
not switch to another settings shell.

The installed Meo desktop must provide both Settings desktop entries alongside
the top bar, either in the same package or through a declared dependency.
Specialized platform tools remain available only from the explicitly labelled
Advanced compatibility pages inside Meo Settings.
