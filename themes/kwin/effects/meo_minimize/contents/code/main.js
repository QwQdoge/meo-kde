/*
    SPDX-FileCopyrightText: 2026 MeoArch contributors
    SPDX-License-Identifier: GPL-2.0-or-later

    ChromeOS-inspired minimize/restore animation: preserves aspect ratio via
    uniform scaling while gliding smoothly into and out of the Shelf icon.
*/

"use strict";

var meoMinimizeEffect = {
    minimizeDuration: animationTime(240),
    restoreDuration: animationTime(260),
    minScale: 0.16,

    loadConfig: function () {
        const minMs = effect.readConfig("MinimizeDuration", 240) || 240;
        const restoreMs = effect.readConfig("RestoreDuration", 260) || 260;
        meoMinimizeEffect.minimizeDuration = animationTime(minMs);
        meoMinimizeEffect.restoreDuration = animationTime(restoreMs);
        meoMinimizeEffect.minScale = effect.readConfig("MinScale", 0.16);
    },

    iconGeometry: function (window) {
        var iconRect = window.iconGeometry;
        if (iconRect.width !== 0 && iconRect.height !== 0) {
            return iconRect;
        }
        var windowRect = window.geometry;
        return {
            x: windowRect.x + windowRect.width / 2,
            y: windowRect.y + windowRect.height,
            width: 0,
            height: 0
        };
    },

    deltaToIcon: function (windowRect, iconRect) {
        const windowCenterX = windowRect.x + windowRect.width / 2;
        const windowCenterY = windowRect.y + windowRect.height / 2;
        const iconCenterX = iconRect.x + iconRect.width / 2;
        const iconCenterY = iconRect.y + iconRect.height / 2;
        return {
            value1: iconCenterX - windowCenterX,
            value2: iconCenterY - windowCenterY
        };
    },

    slotWindowMinimized: function (window) {
        if (effects.hasActiveFullScreenEffect) {
            return;
        }

        window.setData(Effect.WindowForceBlurRole, true);

        if (window.meoUnminimizeAnimation) {
            if (redirect(window.meoUnminimizeAnimation, Effect.Backward)) {
                return;
            }
            cancel(window.meoUnminimizeAnimation);
            delete window.meoUnminimizeAnimation;
        }

        if (window.meoMinimizeAnimation) {
            if (redirect(window.meoMinimizeAnimation, Effect.Forward)) {
                return;
            }
            cancel(window.meoMinimizeAnimation);
        }

        var windowRect = window.geometry;
        var iconRect = meoMinimizeEffect.iconGeometry(window);
        var delta = meoMinimizeEffect.deltaToIcon(windowRect, iconRect);

        window.meoMinimizeAnimation = animate({
            window: window,
            curve: QEasingCurve.InCubic,
            duration: meoMinimizeEffect.minimizeDuration,
            keepAlive: false,
            animations: [
                {
                    type: Effect.Scale,
                    from: 1.0,
                    to: meoMinimizeEffect.minScale
                },
                {
                    type: Effect.Translation,
                    from: { value1: 0.0, value2: 0.0 },
                    to: delta
                },
                {
                    type: Effect.Opacity,
                    from: 1.0,
                    to: 0.0
                }
            ]
        });
    },

    slotWindowUnminimized: function (window) {
        if (effects.hasActiveFullScreenEffect) {
            return;
        }

        window.setData(Effect.WindowForceBlurRole, true);

        if (window.meoMinimizeAnimation) {
            if (redirect(window.meoMinimizeAnimation, Effect.Backward)) {
                return;
            }
            cancel(window.meoMinimizeAnimation);
            delete window.meoMinimizeAnimation;
        }

        if (window.meoUnminimizeAnimation) {
            if (redirect(window.meoUnminimizeAnimation, Effect.Forward)) {
                return;
            }
            cancel(window.meoUnminimizeAnimation);
        }

        var windowRect = window.geometry;
        var iconRect = meoMinimizeEffect.iconGeometry(window);
        var delta = meoMinimizeEffect.deltaToIcon(windowRect, iconRect);
        const fadeDuration = Math.max(1, Math.round(meoMinimizeEffect.restoreDuration * 0.5));

        window.meoUnminimizeAnimation = animate({
            window: window,
            curve: QEasingCurve.OutQuart,
            duration: meoMinimizeEffect.restoreDuration,
            keepAlive: false,
            animations: [
                {
                    type: Effect.Scale,
                    from: meoMinimizeEffect.minScale,
                    to: 1.0
                },
                {
                    type: Effect.Translation,
                    from: delta,
                    to: { value1: 0.0, value2: 0.0 }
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
    },

    slotWindowAdded: function (window) {
        window.minimizedChanged.connect(() => {
            if (window.minimized) {
                meoMinimizeEffect.slotWindowMinimized(window);
            } else {
                meoMinimizeEffect.slotWindowUnminimized(window);
            }
        });
    },

    restoreForceBlurState: function (window) {
        window.setData(Effect.WindowForceBlurRole, null);
    },

    init: function () {
        effect.configChanged.connect(meoMinimizeEffect.loadConfig);
        effect.animationEnded.connect(this.restoreForceBlurState.bind(this));

        effects.windowAdded.connect(meoMinimizeEffect.slotWindowAdded);
        for (const window of effects.stackingOrder) {
            meoMinimizeEffect.slotWindowAdded(window);
        }
    }
};

meoMinimizeEffect.init();
