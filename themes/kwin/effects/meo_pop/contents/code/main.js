/*
    SPDX-FileCopyrightText: 2026 MeoArch contributors
    SPDX-License-Identifier: GPL-2.0-or-later

    ChromeOS / Material 3 Expressive inspired window open/close animation.
    Windows pop smoothly from their center (0.90 -> 1.00 scale with a subtle
    14px upward settle and quick opacity fade-in) and retract cleanly on close.
*/

"use strict";

const blacklist = {
    "ksmserver ksmserver": [],
    "ksmserver-logout-greeter ksmserver-logout-greeter": [],
    "ksplashqml ksplashqml": [],
    "spectacle org.kde.spectacle": ["region-editor"],
};

class MeoPopEffect {
    constructor() {
        effect.configChanged.connect(this.loadConfig.bind(this));
        effect.animationEnded.connect(this.cleanupForcedRoles.bind(this));
        effects.windowAdded.connect(this.slotWindowAdded.bind(this));
        effects.windowClosed.connect(this.slotWindowClosed.bind(this));
        effects.windowDataChanged.connect(this.slotWindowDataChanged.bind(this));

        this.loadConfig();
    }

    loadConfig() {
        const openMs = effect.readConfig("OpenDuration", 260) || 260;
        const closeMs = effect.readConfig("CloseDuration", 160) || 160;
        this.openDuration = animationTime(openMs);
        this.closeDuration = animationTime(closeMs);
        this.inScale = effect.readConfig("InScale", 0.90);
        this.outScale = effect.readConfig("OutScale", 0.92);
        this.riseOffset = effect.readConfig("RiseOffset", 14);
    }

    static isTargetWindow(window) {
        if (window.windowClass === "plasmashell plasmashell"
                || window.windowClass === "plasmashell org.kde.plasmashell") {
            return window.hasDecoration;
        }

        const blacklistedTags = blacklist[window.windowClass];
        if (blacklistedTags && (blacklistedTags.length === 0 || blacklistedTags.includes(window.tag))) {
            return false;
        }

        if (window.hasDecoration) {
            return true;
        }

        if (window.popupWindow || window.lockScreen || window.outline || !window.managed) {
            return false;
        }

        return window.normalWindow || window.dialog;
    }

    setupForcedRoles(window) {
        window.setData(Effect.WindowForceBackgroundContrastRole, true);
        window.setData(Effect.WindowForceBlurRole, true);
    }

    cleanupForcedRoles(window) {
        window.setData(Effect.WindowForceBackgroundContrastRole, null);
        window.setData(Effect.WindowForceBlurRole, null);
    }

    slotWindowAdded(window) {
        if (effects.hasActiveFullScreenEffect) {
            return;
        }
        if (!MeoPopEffect.isTargetWindow(window) || !window.visible) {
            return;
        }
        if (effect.isGrabbed(window, Effect.WindowAddedGrabRole)) {
            return;
        }
        this.setupForcedRoles(window);
        const fadeDuration = Math.max(1, Math.round(this.openDuration * 0.45));
        window.meoPopInAnimation = animate({
            window: window,
            curve: QEasingCurve.OutQuart,
            duration: this.openDuration,
            animations: [
                {
                    type: Effect.Scale,
                    from: this.inScale,
                    to: 1.0
                },
                {
                    type: Effect.Translation,
                    from: {
                        value1: 0.0,
                        value2: this.riseOffset
                    },
                    to: {
                        value1: 0.0,
                        value2: 0.0
                    }
                },
                {
                    type: Effect.Opacity,
                    curve: QEasingCurve.OutCubic,
                    duration: fadeDuration,
                    from: 0.0,
                    to: 1.0
                }
            ]
        });
    }

    slotWindowClosed(window) {
        if (effects.hasActiveFullScreenEffect) {
            return;
        }
        if (!MeoPopEffect.isTargetWindow(window) || !window.visible || window.skipsCloseAnimation) {
            return;
        }
        if (effect.isGrabbed(window, Effect.WindowClosedGrabRole)) {
            return;
        }
        if (window.meoPopInAnimation) {
            cancel(window.meoPopInAnimation);
            delete window.meoPopInAnimation;
        }
        this.setupForcedRoles(window);
        window.meoPopOutAnimation = animate({
            window: window,
            curve: QEasingCurve.InCubic,
            duration: this.closeDuration,
            animations: [
                {
                    type: Effect.Scale,
                    from: 1.0,
                    to: this.outScale
                },
                {
                    type: Effect.Translation,
                    from: {
                        value1: 0.0,
                        value2: 0.0
                    },
                    to: {
                        value1: 0.0,
                        value2: Math.round(this.riseOffset * 0.5)
                    }
                },
                {
                    type: Effect.Opacity,
                    from: 1.0,
                    to: 0.0
                }
            ]
        });
    }

    slotWindowDataChanged(window, role) {
        if (role === Effect.WindowAddedGrabRole) {
            if (window.meoPopInAnimation && effect.isGrabbed(window, role)) {
                cancel(window.meoPopInAnimation);
                delete window.meoPopInAnimation;
                this.cleanupForcedRoles(window);
            }
        } else if (role === Effect.WindowClosedGrabRole) {
            if (window.meoPopOutAnimation && effect.isGrabbed(window, role)) {
                cancel(window.meoPopOutAnimation);
                delete window.meoPopOutAnimation;
                this.cleanupForcedRoles(window);
            }
        }
    }
}

new MeoPopEffect();
