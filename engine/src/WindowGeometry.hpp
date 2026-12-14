#include <hyprland/src/desktop/view/window/WindowPresentation.hpp>
#pragma once

#include "Globals.hpp"
#include "RenderContext.hpp"

#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprutils/math/Box.hpp>
#include <algorithm>
#include <optional>

namespace WindowGeometry {

// How far a window's pane reaches beyond the window itself, in logical pixels:
// the width of the border Hyprland keeps round the window, when the border is
// glass (windows:border), and nothing otherwise. It is the window's own border
// width that is taken, so a rule that takes a window's border away takes its
// frame away too, and a fullscreen window, which has none, gets none.
[[nodiscard]] inline float glassBorder(PHLWINDOW window) {
    if (!window || !g_pGlobalState)
        return 0.0f;
    const auto& config = g_pGlobalState->config;
    if (!config.windowsBorder || !**config.windowsBorder)
        return 0.0f;
    return static_cast<float>(std::max(0, window->presentation().borderSize()));
}

[[nodiscard]] inline std::optional<CBox> computeWindowBox(PHLWINDOW window, PHLMONITOR monitor) {
    if (!window || !monitor)
        return std::nullopt;

    const auto workspace = window->m_workspace;
    const auto workspaceOffset = workspace && !(window->m_state & Desktop::View::WINDOW_STATE_PINNED)
        ? workspace->m_renderOffset->value()
        : Vector2D();

    auto box = window->getWindowMainSurfaceBox();
    box.expand(glassBorder(window));
    box.translate(workspaceOffset);
    box.translate(-monitor->m_position + window->presentation().floatingOffset());
    box.scale(monitor->m_scale);
    box.round();
    return box;
}

// Global-logical box (no monitor translate, no scale) — layout coordinates,
// not the monitor-local physical pixels computeWindowBox() returns. Shared by
// CGlassDecoration::damageEntire() (paddingPx = GlassRenderer::SAMPLE_PADDING_PX)
// and BackgroundDamageObserver's window overlap test, which must use the same
// coordinate family as the observer's damagedBox (also global-logical).
[[nodiscard]] inline std::optional<CBox> computePaddedGlobalBox(PHLWINDOW window, float paddingPx) {
    if (!window)
        return std::nullopt;

    const auto workspace = window->m_workspace;
    auto box = window->getWindowMainSurfaceBox();

    // A slide translates content under a still window with no geometry change
    // of its own; only relevant while the workspace is actually animating.
    if (workspace && workspace->m_renderOffset->isBeingAnimated() && !(window->m_state & Desktop::View::WINDOW_STATE_PINNED))
        box.translate(workspace->m_renderOffset->value());
    box.translate(window->presentation().floatingOffset());

    const auto monitor = window->m_monitor.lock();
    const float scale = monitor ? monitor->m_scale : 1.0f;
    box.expand(glassBorder(window) + paddingPx / scale);

    return box;
}

// The monitor transform CGlassDecoration::renderPass() applies to its own
// transformBox, factored out so CGlassPassElement::needsLiveBlur() can apply
// it identically to the box it evaluates wantsBackgroundResample() against —
// the two must agree on 90/270-degree-rotated monitors.
[[nodiscard]] inline CBox applyMonitorTransform(CBox box, PHLMONITOR monitor) {
    if (!monitor)
        return box;

    const auto transform = Math::wlTransformToHyprutils(Math::invertTransform(VetroRender::framebufferTransform(monitor)));
    box.transform(transform, monitor->m_transformedSize.x, monitor->m_transformedSize.y);
    return box;
}

} // namespace WindowGeometry
