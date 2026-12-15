#pragma once
#include <unordered_map>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/desktop/view/window/WindowPresentation.hpp>
#include <hyprland/src/desktop/view/window/WindowEffectsController.hpp>
#include <hyprland/src/render/transformer/TransformerList.hpp>
namespace VetroRender {
inline thread_local Render::CRenderContext* active = nullptr;
inline Render::CRenderContext& context() {
    return active ? *active : g_pHyprRenderer->context();
}
// Which way the framebuffer being drawn into is turned. Hyprland 0.57 draws an output with a
// transform into a framebuffer in the orientation the user sees (m_transformedSize: 1080x2560 for
// a 2560x1080 panel on its side) and turns it only when it is scanned out, so a box in monitor
// pixels is already where it lands and needs no turning. Older builds drew into the panel's native
// orientation (m_pixelSize) and the box had to be turned to it. A quarter turn shows which it is by
// the framebuffer's size. A half turn or a flip keeps the size, so it cannot show it, but the
// renderer treats every output alike: what a quarter-turned output was seen to do is what they do.
// Until one has been seen, it is what 0.57 does.
inline bool quarterTurned(const PHLMONITOR& monitor) {
    return monitor && (monitor->m_transform == WL_OUTPUT_TRANSFORM_90 || monitor->m_transform == WL_OUTPUT_TRANSFORM_270 ||
                       monitor->m_transform == WL_OUTPUT_TRANSFORM_FLIPPED_90 || monitor->m_transform == WL_OUTPUT_TRANSFORM_FLIPPED_270) &&
        monitor->m_pixelSize != monitor->m_transformedSize;
}
inline bool turnedFramebuffer(const PHLMONITOR& monitor) {
    if (!monitor || monitor->m_transform == WL_OUTPUT_TRANSFORM_NORMAL)
        return false;
    static bool turned = true;
    if (quarterTurned(monitor))
        if (const auto& fb = context().m_data.currentFB; fb && (fb->m_size == monitor->m_transformedSize || fb->m_size == monitor->m_pixelSize))
            turned = fb->m_size == monitor->m_transformedSize;
    return turned;
}
// The turn a box in monitor pixels needs to land in the framebuffer: none when the framebuffer is turned too.
inline wl_output_transform framebufferTransform(const PHLMONITOR& monitor) {
    if (!monitor)
        return WL_OUTPUT_TRANSFORM_NORMAL;
    return turnedFramebuffer(monitor) ? WL_OUTPUT_TRANSFORM_NORMAL : monitor->m_transform;
}
// The framebuffer's size in pixels.
inline Vector2D framebufferSize(const PHLMONITOR& monitor) {
    return turnedFramebuffer(monitor) ? monitor->m_transformedSize : monitor->m_pixelSize;
}
class Scope {
    Render::CRenderContext* previous;
public:
    explicit Scope(Render::CRenderContext& ctx) : previous(active) { active = &ctx; }
    ~Scope() { active = previous; }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
};
}
