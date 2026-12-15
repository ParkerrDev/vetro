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
// Hyprland 0.57 draws in the orientation the user sees and turns the image at scanout.
// Only a quarter turn on a non-square output lets us distinguish this by size from
// a native framebuffer. Remember that observation for this output between frames.
inline bool turnedFramebuffer(const PHLMONITOR& monitor) {
    if (!monitor || monitor->m_transform == WL_OUTPUT_TRANSFORM_NORMAL)
        return false;
    if (monitor->m_pixelSize == monitor->m_transformedSize)
        return true;

    static std::unordered_map<MONITORID, bool> known;
    const auto& data = context().m_data;
    const auto& fb   = data.currentFB;
    if (fb && data.pMonitor.lock() == monitor && (fb->m_size == monitor->m_transformedSize || fb->m_size == monitor->m_pixelSize))
        known[monitor->m_id] = fb->m_size == monitor->m_transformedSize;
    const auto it = known.find(monitor->m_id);
    return it == known.end() || it->second;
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
