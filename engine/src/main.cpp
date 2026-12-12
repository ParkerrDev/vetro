#include "RenderContext.hpp"
#include "BackgroundDamageObserver.hpp"
#include "Beneath.hpp"
#include "Diagnostics.hpp"
#include "GlassDecoration.hpp"
#include "GlassLayerCompositeElement.hpp"
#include "GlassLayerPassElement.hpp"
#include "GlassLayerSurface.hpp"
#include "GlassRenderer.hpp"
#include "Backdrop.hpp"
#include "GlassSubsurfaceCompositeElement.hpp"
#include "GlassSubsurfacePassElement.hpp"
#include "GlassSubsurfaceState.hpp"
#include "Globals.hpp"
#include "ItemHints.hpp"
#include "LayerGeometry.hpp"
#include "LoadGuard.hpp"
#include "Motion.hpp"
#include "PluginConfig.hpp"
#include "RenderGuards.hpp"
#include "SubsurfaceGeometry.hpp"
#include "Tuning.hpp"

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/workspace/HLWorkspace.hpp>
#include <hyprland/src/desktop/view/LayerSurface.hpp>
#include <hyprland/src/state/WorkspaceState.hpp>
#include <hyprland/src/desktop/view/WLSurface.hpp>
#include <hyprland/src/helpers/time/Time.hpp>
#include <hyprland/src/managers/fullscreen/FullscreenController.hpp>
#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/managers/SessionLockManager.hpp>
#include <hyprland/src/render/pass/Pass.hpp>
#include <hyprland/src/render/pass/SurfacePassElement.hpp>
#include <hyprland/src/helpers/Color.hpp>
#include <hyprland/src/config/ConfigManager.hpp>
#include <hyprland/src/config/supplementary/propRefresher/PropRefresher.hpp>
#include <hyprland/src/debug/log/Logger.hpp>
#include <hyprland/src/event/EventBus.hpp>

#include <algorithm>
#include <cstdlib>
#include <dlfcn.h>
#include <optional>
#include <sstream>

static void clearLayerGlassOnClose(PHLLS layerSurface) {
    if (!g_pGlobalState || !layerSurface)
        return;

    // Drop cached layer glass immediately. Otherwise the previous glass output
    // can remain in the damage history while Hyprland switches to its close
    // snapshot path, showing stale/black pixels for a frame.
    std::erase_if(g_pGlobalState->layerSurfaces, [&](const auto& pair) {
        const auto owner = pair.second->getLayerSurface();
        return !owner || owner == layerSurface;
    });

    // A layer that goes away commits nothing, so no damage observer tells the
    // glass drawn over it that what it sampled is gone: the generation does.
    if (auto monitor = layerSurface->m_monitor.lock()) {
        g_pGlobalState->bumpSceneGeneration(monitor);
        g_pHyprRenderer->damageMonitor(monitor);
    }
}

// A layer that appears changes what the glass above it shows, and its first
// commit may come before anything watches its surface.
static void onLayerOpened(PHLLS layerSurface) {
    if (!g_pGlobalState || !layerSurface)
        return;

    if (auto monitor = layerSurface->m_monitor.lock())
        g_pGlobalState->bumpSceneGeneration(monitor);
}

static void onMonitorGone(PHLMONITOR monitor) {
    if (!g_pGlobalState || !monitor)
        return;

    // The monitor is gone, so its framebuffers can never be reused: drop them
    // instead of keeping dead entries around indefinitely.
    g_pGlobalState->subsurfaceTempFramebuffers.erase(monitor->m_id);
    Backdrop::forget(monitor->m_id);
    Motion::onMonitorGone(monitor->m_id);
}

static void onNewWindow(PHLWINDOW window) {
    if (std::ranges::any_of(window->presentation().decorations(),
                            [](const auto& decoration) { return decoration->getDisplayName() == "HyprGlass"; }))
        return;

    auto decoration = makeShared<CGlassDecoration>(window);
    g_pGlobalState->decorations.emplace_back(decoration);
    decoration->m_self = decoration;
    HyprlandAPI::addWindowDecoration(PHANDLE, window, std::move(decoration));
}

static void onCloseWindow(PHLWINDOW window) {
    std::erase_if(g_pGlobalState->decorations, [&window](const auto& decoration) {
        auto* deco = decoration.get();
        return !deco || deco->getOwner() == window;
    });
}

CGlassDecoration* glassDecorationFor(const PHLWINDOW& window) {
    for (const auto& decoration : g_pGlobalState->decorations) {
        auto* deco = decoration.get();
        if (deco && deco->ownsWindow(window))
            return deco;
    }
    return nullptr;
}

// Hyprland skips window decorations when internal fullscreen mode is
// FSMODE_FULLSCREEN, queue the glass pass from RENDER_PRE_WINDOW to avoid double-queue.
// The caller has already gated on the real monitor pass and locked both handles.
static void drawGlassForFullscreenWindow(const PHLWINDOW& window, const PHLMONITOR& monitor) {
    // decorations render normally, draw() already ran
    if (Fullscreen::controller()->getFullscreenModes(window).internal != Fullscreen::FSMODE_FULLSCREEN)
        return;

    // solitary frames render no background to sample
    if (monitor->m_solitaryClient.lock() == window)
        return;

    if (auto* deco = glassDecorationFor(window))
        deco->draw(VetroRender::context(), monitor, 1.f, window->presentation().renderPresentation()); // alpha unused, recomputed in renderPass
}

// ── Duplicate window copies ──────────────────────────────────────────────────

// Every special workspace with alpha left gets its own pass over the same window
// list, and no render stage names the workspace a pass is drawing.
static bool otherSpecialWorkspaceVisible(const PHLWORKSPACE& workspace) {
    for (const auto& ref : State::workspaceState()->workspaces()) {
        const auto other = ref.lock();
        if (!other || other == workspace || !(other->type() == Workspace::eWorkspaceType::SPECIAL))
            continue;
        if (other->m_alpha->value() > 0.f)
            return true;
    }
    return false;
}

// Mirrors renderWorkspaceWindowsFullscreen(): a floating window allowed over
// fullscreen is rendered once below the fullscreen window and once above it.
// True only for the first of those two copies, false whenever anything is
// unclear — a wrong true drops a window for a frame.
// Caller established: real monitor pass, not a snapshot, and !isFullscreen(window).
// The fullscreen-window lookup gates the clauses that walk state
// (isFadingOutUnderFullscreen, shouldRenderOverFullscreen, shouldRenderWindow),
// so an ordinary window render pays member loads and that one lookup.
static bool isRedundantCopy(const PHLWINDOW& window, const PHLMONITOR& monitor) {
    const auto& dedupe = g_pGlobalState->dedupe;

    // the "and floating ones too" loop, below the fullscreen window
    if (!window->isFloating())
        return false;

    // pinned windows get a third render after the workspace passes, and nothing
    // in the render stages tells it apart from these two
    if ((window->m_state & Desktop::View::WINDOW_STATE_PINNED))
        return false;

    // the "then render windows over fullscreen" loop must redraw it
    if (!window->mapped())
        return false;

    // this must be the copy below the fullscreen window, which is rendered
    // between the two loops
    if (dedupe.sawFullscreen)
        return false;
    if (std::ranges::find(dedupe.dropped, window.get()) != dedupe.dropped.end())
        return false;

    const auto workspace = window->m_workspace;

    // the fullscreen render path runs for this workspace
    if (!workspace || workspace->m_monitor != monitor)
        return false;
    if (workspace != monitor->m_activeWorkspace && workspace != monitor->m_activeSpecialWorkspace)
        return false;

    // the loop between the two must find its fullscreen window, or it bails out
    // before the second one and this copy is the only one of the frame
    const auto fullscreenWindow = Fullscreen::controller()->getFullscreenWindow(workspace);
    if (!fullscreenWindow || fullscreenWindow->m_workspace != workspace || !Fullscreen::controller()->isFullscreen(fullscreenWindow))
        return false;

    if (window->m_monitor == workspace->m_monitor && (workspace->type() == Workspace::eWorkspaceType::SPECIAL) != window->onSpecialWorkspace())
        return false;
    if ((workspace->type() == Workspace::eWorkspaceType::SPECIAL) && (window->m_monitor != workspace->m_monitor || otherSpecialWorkspaceVisible(workspace)))
        return false;

    if (window->isFadingOutUnderFullscreen() || !window->shouldRenderOverFullscreen())
        return false;

    // the pre-filter both loops share
    if (window->presentation().alphaValue(Desktop::View::WINDOW_ALPHA_FADE) * window->presentation().alphaValue(Desktop::View::WINDOW_ALPHA_FULLSCREEN) == 0.f)
        return false;

    return g_pHyprRenderer->shouldRenderWindow(window, monitor);
}

static void beginWindowRender() {
    // the real monitor pass only: overview/screencopy framebuffers and snapshots
    // render the window once and have no scene behind to sample
    if (VetroRender::context().m_data.projectionType != Render::RPT_MONITOR || VetroRender::context().m_renderingSnapshot)
        return;

    const auto window  = VetroRender::context().m_data.currentWindow.lock();
    const auto monitor = VetroRender::context().m_data.pMonitor.lock();
    if (!window || !monitor)
        return;

    // overview/thumbnail plugins render this window standalone into their own
    // framebuffer — a foreign replay must not touch dedupe bookkeeping either,
    // not just skip glass.
    if (RenderGuards::isForeignRender())
        return;

    auto& dedupe = g_pGlobalState->dedupe;

    // the flag only goes up and nothing after it is a candidate, so the
    // fullscreen lookup stops once the fullscreen window has been rendered
    if (!dedupe.sawFullscreen) {
        if (Fullscreen::controller()->isFullscreen(window))
            dedupe.sawFullscreen = true;
        // renderWindow queues its surfaces, shadow and border through
        // addPassElement, so redirecting the pass for its duration drops that
        // whole copy. Popups bypass it (m_renderPass.add) and still land under
        // the fullscreen window. Our own glass is skipped in queueGlassPass.
        else if (!dedupe.guard && isRedundantCopy(window, monitor)) {
            dedupe.sink.clear();
            dedupe.guard = g_pHyprRenderer->redirectPass(VetroRender::context(), &dedupe.sink);
            dedupe.dropped.push_back(window.get());
        }
    }

    drawGlassForFullscreenWindow(window, monitor);
}

static void endWindowRender() {
    auto& dedupe = g_pGlobalState->dedupe;
    if (!dedupe.guard)
        return;

    dedupe.guard.reset();
    dedupe.sink.clear();
}

static void onRenderStage(eRenderStage stage) {
    if (!g_pGlobalState)
        return;

    switch (stage) {
        case RENDER_BEGIN:
            // one serial per monitor frame, including the solitary fast path
            // which emits no RENDER_PRE_WINDOWS
            ++g_pGlobalState->frameSerial;
            g_pGlobalState->dedupe.reset();
            if (const auto monitor = VetroRender::context().m_data.pMonitor.lock())
                Diagnostics::recordFrame(monitor->m_id);
            // Subsurface item glass has no per-surface destroy signal to hang
            // an eager erase off (unlike layers/windows), so dead entries are
            // swept here instead — once per monitor frame, far cheaper than
            // the CRenderPass::add hook this state is populated from.
            std::erase_if(g_pGlobalState->subsurfaceGlass, [](const auto& pair) { return pair.first.expired(); });
            Backdrop::beginFrame();
            break;
        case RENDER_PRE_WINDOWS:
            g_pGlobalState->dedupe.resetEpoch();
            break;
        case RENDER_PRE_WINDOW: beginWindowRender(); break;
        case RENDER_POST_WINDOW: endWindowRender(); break;
        // defensive: both stages are past the last renderWindow of the frame, so
        // a leaked guard is released and the sink drops its buffer references
        case RENDER_POST_WINDOWS: g_pGlobalState->dedupe.resetEpoch(); break;
        case RENDER_POST: g_pGlobalState->dedupe.reset(); break;
        default: break;
    }
}

// ── Layer surface support ────────────────────────────────────────────────────

// Parse comma-separated config string into a set of trimmed values.
static void parseCommaSeparated(StringConfigPtr configPtr, std::unordered_set<std::string>& out) {
    out.clear();
    const auto raw = readStringConfig(configPtr);
    if (raw.empty()) return;

    std::istringstream stream{std::string(raw)};
    std::string token;
    while (std::getline(stream, token, ',')) {
        auto start = token.find_first_not_of(" \t");
        auto end   = token.find_last_not_of(" \t");
        if (start != std::string::npos)
            out.insert(token.substr(start, end - start + 1));
    }
}

// Parse comma-separated "key<sep>value" pairs. The callback receives (key, valueStr) for each pair.
template <typename Fn>
static void parseKeyValuePairs(StringConfigPtr configPtr, char separator, Fn&& callback) {
    const auto raw = readStringConfig(configPtr);
    if (raw.empty()) return;

    std::istringstream stream{std::string(raw)};
    std::string token;
    while (std::getline(stream, token, ',')) {
        auto sepPos = token.rfind(separator);
        if (sepPos == std::string::npos) continue;

        auto kStart = token.find_first_not_of(" \t");
        auto kEnd   = token.find_last_not_of(" \t", sepPos - 1);
        auto vStart = token.find_first_not_of(" \t", sepPos + 1);
        auto vEnd   = token.find_last_not_of(" \t");

        if (kStart != std::string::npos && kEnd != std::string::npos &&
            vStart != std::string::npos && vEnd != std::string::npos && kStart <= kEnd && vStart <= vEnd) {
            callback(token.substr(kStart, kEnd - kStart + 1),
                     token.substr(vStart, vEnd - vStart + 1));
        }
    }
}

static void parseLayerNamespaceFilters() {
    const auto& config = g_pGlobalState->config;
    parseCommaSeparated(config.layersNamespaces, g_pGlobalState->layerNamespaceFilter);
    parseCommaSeparated(config.layersExcludeNamespaces, g_pGlobalState->layerNamespaceExclude);

    g_pGlobalState->layerNamespacePresets.clear();
    parseKeyValuePairs(config.layersNamespacePresets, ':', [&](const std::string& ns, const std::string& preset) {
        g_pGlobalState->layerNamespacePresets.emplace(ns, preset);
    });

    g_pGlobalState->layerNamespaceMaskThresholds.clear();
    parseKeyValuePairs(config.layersNamespaceMaskThresholds, '=', [&](const std::string& ns, const std::string& val) {
        try { g_pGlobalState->layerNamespaceMaskThresholds.emplace(ns, std::stof(val)); } catch (...) {}
    });

    g_pGlobalState->layerNamespaceLiveResample.clear();
    parseKeyValuePairs(config.layersNamespaceLiveResample, '=', [&](const std::string& ns, const std::string& val) {
        if (val == "1" || val == "true" || val == "on" || val == "yes")
            g_pGlobalState->layerNamespaceLiveResample[ns] = true;
        else if (val == "0" || val == "false" || val == "off" || val == "no")
            g_pGlobalState->layerNamespaceLiveResample[ns] = false;
    });

    g_pGlobalState->layerNamespaceMaskModes.clear();
    parseKeyValuePairs(config.layersNamespaceMaskModes, '=', [&](const std::string& ns, const std::string& val) {
        if (auto mode = parseLayerMaskMode(val))
            g_pGlobalState->layerNamespaceMaskModes[ns] = *mode;
    });

    g_pGlobalState->layerNamespaceMaskFeathers.clear();
    parseKeyValuePairs(config.layersNamespaceMaskFeathers, '=', [&](const std::string& ns, const std::string& val) {
        try { g_pGlobalState->layerNamespaceMaskFeathers.emplace(ns, std::stof(val)); } catch (...) {}
    });
}

static bool shouldGlassLayer(const std::string& ns) {
    // Exclusion takes priority
    if (g_pGlobalState->layerNamespaceExclude.contains(ns))
        return false;

    const auto& include = g_pGlobalState->layerNamespaceFilter;
    if (include.empty())
        return true;

    return include.contains(ns);
}

// Makes shouldBlur(PHLLS) return false for one renderLayer() call by mutating the
// surface state it reads; restored before any deferred pass element runs.
struct SLayerBlurSuppression {
    SP<Desktop::View::CWLSurface> surface;
    bool                          mutatedRegion    = false;
    bool                          mutatedHasEffect = false;
    CRegion                       savedRegion;

    explicit SLayerBlurSuppression(SP<Desktop::View::CWLSurface> wlSurface) : surface(std::move(wlSurface)) {
        if (!surface)
            return;
        if (surface->m_hasBackgroundEffect) {
            savedRegion = surface->m_blurRegion;
            surface->m_blurRegion.clear();
            mutatedRegion = true;
        } else {
            surface->m_hasBackgroundEffect = true;
            mutatedHasEffect               = true;
        }
    }

    ~SLayerBlurSuppression() {
        if (!surface)
            return;
        if (mutatedRegion)
            surface->m_blurRegion = savedRegion;
        if (mutatedHasEffect)
            surface->m_hasBackgroundEffect = false;
    }
};

// Both consumers of the surface observer in one place: layers when they are
// enabled, windows when any tier configures self_sample. Walks every preset, so
// it belongs only where the config can actually have changed.
static void refreshSurfaceObserver() {
    if (!g_pGlobalState)
        return;

    g_pGlobalState->selfSampleConfigured = anySelfSampleConfigured(g_pGlobalState->config, g_pGlobalState->customPresets);
    BackgroundDamageObserver::refreshEnabled();
}

// A popup takes the parent's material but has its own mask, bounds and
// cached backdrop. Sharing the bar's state would replace the bar's lens.
static std::shared_ptr<CGlassLayerSurface> layerState(const PHLLS& layer, const SP<CWLSurfaceResource>& resource) {
    auto& state = g_pGlobalState->layerSurfaces[WP<CWLSurfaceResource>(resource)];
    if (!state || state->getLayerSurface() != layer)
        state = std::make_shared<CGlassLayerSurface>(layer);
    return state;
}

static CGlassLayerPassElement::SGlassLayerPassData layerPass(const std::shared_ptr<CGlassLayerSurface>& state, PHLMONITOR monitor, float alpha) {
    // Requested here, while the pass is built: a pre-surface element that
    // simplify() discards still keeps the backdrop alive.
    const bool xray = state->resolveXray();
    if (xray)
        Backdrop::request(monitor);

    // The lens model (docs/model.md) draws its glass in the pre-surface
    // element, under the layer, and needs neither redirect nor composite.
    const bool model = state->usesModel(monitor);
    state->setModelActive(model);

    // Pre-surface: sample+blur background, redirect currentFB → temp FBO
    CGlassLayerPassElement::SGlassLayerPassData preData{state, alpha, xray, model, {}};
    // the windows drawn before this layer that its panes may read, with room
    // for the furthest a pane reads beyond its outline
    if (xray && model && Tuning::seeWindows()) {
        constexpr double PANE_REACH = 160.0;
        if (const auto box = state->pixelBox(monitor))
            preData.under = Beneath::under(monitor, box->copy().expand(PANE_REACH), nullptr);
    }
    return preData;
}

using renderLayerFn = void (*)(Render::IHyprRenderer*, Render::CRenderContext&, PHLLS, PHLMONITOR, const Time::steady_tp&, bool, bool, bool);

static void hkRenderLayer(Render::IHyprRenderer* thisptr, Render::CRenderContext& ctx, PHLLS layerSurface, PHLMONITOR monitor,
                           const Time::steady_tp& now, bool popups, bool lockscreen, bool workspaceScene) {
    const VetroRender::Scope renderScope(ctx);
    const auto& config = g_pGlobalState->config;

    // layers:enabled can flip without a config reload (hyprctl keyword), so follow it
    // here too; this is a no-op once the observer is in the requested state.
    // self_sample is followed from the window path, which resolves it anyway.
    BackgroundDamageObserver::refreshEnabled();

    // Hyprland renders closing layers from snapshots. Do not inject the glass
    // pipeline while that snapshot is being captured: the snapshot framebuffer
    // starts transparent/black, so sampling it as a background can bake a black
    // rectangle into the fade-out snapshot.
    if (VetroRender::context().m_renderingSnapshot) {
        ((renderLayerFn)g_pGlobalState->renderLayerHook->m_original)(thisptr, ctx, layerSurface, monitor, now, popups, lockscreen, workspaceScene);
        return;
    }

    // Leave a foreign render entirely alone: no cache creation, no generation bump,
    // no layer registration. Its framebuffer holds content the real frame must not
    // inherit, and its geometry is not the one our caches are keyed on.
    if (RenderGuards::isForeignRender()) {
        ((renderLayerFn)g_pGlobalState->renderLayerHook->m_original)(thisptr, ctx, layerSurface, monitor, now, popups, lockscreen, workspaceScene);
        return;
    }

    // A locked screen shows the lock and nothing else. Glass injected here would
    // lie over it: the panes of cards whose own content the lock is hiding.
    if (g_pSessionLockManager && g_pSessionLockManager->isSessionLocked()) {
        ((renderLayerFn)g_pGlobalState->renderLayerHook->m_original)(thisptr, ctx, layerSurface, monitor, now, popups, lockscreen, workspaceScene);
        return;
    }

    std::erase_if(g_pGlobalState->layerSurfaces, [](const auto& pair) {
        return pair.first.expired() || !pair.second->getLayerSurface();
    });

    // Hyprland emits each popup separately in the later surface pass.
    if (!popups && layerSurface && config.layersEnabled && **config.layersEnabled && shouldGlassLayer(layerSurface->m_namespace)) {
        const auto resource = layerSurface->wlSurface() ? layerSurface->wlSurface()->resource() : nullptr;
        if (!resource || !layerSurface->mapped()) {
            ((renderLayerFn)g_pGlobalState->renderLayerHook->m_original)(thisptr, ctx, layerSurface, monitor, now, popups, lockscreen, workspaceScene);
            return;
        }
        const auto state = layerState(layerSurface, resource);

        float alpha = layerSurface->alpha().getTotal();
        if (alpha < 0.001f) {
            ((renderLayerFn)g_pGlobalState->renderLayerHook->m_original)(thisptr, ctx, layerSurface, monitor, now, popups, lockscreen, workspaceScene);
            return;
        }

        // nothing to glass this frame (region mode without a bound region, or an
        // explicit empty region): render as Hyprland normally would
        const auto maskSource = state->resolveMaskSource();
        if (maskSource == CGlassLayerSurface::EMaskSource::NONE) {
            ((renderLayerFn)g_pGlobalState->renderLayerHook->m_original)(thisptr, ctx, layerSurface, monitor, now, popups, lockscreen, workspaceScene);
            return;
        }

        auto preData = layerPass(state, monitor, alpha);
        const bool model = preData.model;
        VetroRender::context().m_pass.add(makeUnique<CGlassLayerPassElement>(preData));

        const bool manageBlur = config.layersManageBlur && **config.layersManageBlur;
        std::optional<SLayerBlurSuppression> blurSuppression;
        if (manageBlur) {
            if (auto wlSurface = layerSurface->wlSurface())
                blurSuppression.emplace(wlSurface);
        }

        // Original renderLayer: surface renders into the redirected temp FBO.
        // The suppression must wrap only this call: shouldBlur() runs inside it,
        // and the composite element must later see the real protocol state.
        ((renderLayerFn)g_pGlobalState->renderLayerHook->m_original)(thisptr, ctx, layerSurface, monitor, now, popups, lockscreen, workspaceScene);
        blurSuppression.reset();

        // Post-surface: restore currentFB, apply glass masked by temp FBO alpha, blit surface
        if (!model) {
            CGlassLayerCompositeElement::SGlassLayerCompositeData postData{state, alpha, maskSource};
            VetroRender::context().m_pass.add(makeUnique<CGlassLayerCompositeElement>(postData));
        }

        state->damageIfMoved();
        return;
    }

    // Call the original renderLayer
    ((renderLayerFn)g_pGlobalState->renderLayerHook->m_original)(thisptr, ctx, layerSurface, monitor, now, popups, lockscreen, workspaceScene);
}

// ── Subsurface item glass support ────────────────────────────────────────────
//
// A glass "item" (toolbar capsule, round button, ...) is a wl_subsurface of an
// app window that declares ext-background-effect-v1 on itself. Unlike layer
// glass (hooked at CHyprRenderer::renderLayer, one call per whole layer
// surface) an item is just one more CSurfacePassElement in a window's own
// surface tree (Renderer.cpp's breadthfirst walk over
// pWindow->wlSurface()->resource()), so the natural interception point is one
// level lower: Render::CRenderPass::add(UP<IPassElement>&&), which every pass
// element — surfaces, borders, shadows, our own layer elements — funnels
// through on its way into the pass.

using renderPassAddFn = void (*)(Render::CRenderPass*, UP<IPassElement>&&);

static void callOriginalRenderPassAdd(Render::CRenderPass* pass, UP<IPassElement>&& el) {
    ((renderPassAddFn)g_pGlobalState->renderPassAddHook->m_original)(pass, std::move(el));
}

// Omarchy PopupCard is an xdg_popup belonging to the bar. Its parent
// supplies the policy, while getTexBox includes the actual anchor and
// the compositor's corrections near a screen edge.
static bool glassBarPopup(Render::CRenderPass* pass, UP<IPassElement>& el, CSurfacePassElement& surface) {
    auto& data = surface.m_data;
    const auto& layer = data.pLS;
    const auto& config = g_pGlobalState->config;
    if (!layer || !data.surface || !layer->mapped() || !data.surface->m_mapped ||
        !config.layersEnabled || !**config.layersEnabled ||
        (layer->m_namespace != "vetro:bar" && layer->m_namespace != "omarchy-bar" && layer->m_namespace != "hyprland-shell:bar") ||
        VetroRender::context().m_renderingSnapshot || RenderGuards::isForeignRender() ||
        (g_pSessionLockManager && g_pSessionLockManager->isSessionLocked()))
        return false;

    // With the stock shell, Vetro paints a separate strip under Omarchy's
    // bar. Its cards still belong to omarchy-bar. Honor an explicit rule for
    // that namespace first, including an exclusion.
    static const std::string strip = "vetro:barglass";
    const auto& ns = layer->m_namespace;
    const bool useStrip = ns == "omarchy-bar" && !g_pGlobalState->layerNamespaceFilter.contains(ns) &&
                          g_pGlobalState->layerNamespaceFilter.contains(strip);
    const auto& material = useStrip ? strip : ns;
    if (g_pGlobalState->layerNamespaceExclude.contains(ns) || !shouldGlassLayer(material))
        return false;

    const auto monitor = data.pMonitor.lock();
    const float alpha = std::clamp(data.alpha * data.fadeAlpha, 0.f, 1.f);
    if (!monitor || alpha < 0.001f || !data.texture || data.texture->m_opaque)
        return false;

    auto box = surface.getTexBox();
    if (!SubsurfaceGeometry::toPixelBox(box, monitor))
        return false;
    const auto state = layerState(layer, data.surface);
    state->setPopup(data.surface, box.translate(monitor->m_position), material);
    auto pre = layerPass(state, monitor, alpha);
    const bool model = pre.model;
    if (config.layersManageBlur && **config.layersManageBlur)
        data.blur = false;
    callOriginalRenderPassAdd(pass, makeUnique<CGlassLayerPassElement>(pre));
    callOriginalRenderPassAdd(pass, std::move(el));
    if (!model) {
        CGlassLayerCompositeElement::SGlassLayerCompositeData post{state, alpha, CGlassLayerSurface::EMaskSource::ALPHA_THRESHOLD};
        callOriginalRenderPassAdd(pass, makeUnique<CGlassLayerCompositeElement>(post));
    }
    state->damageIfMoved();
    return true;
}

// Same enable/disable resolution as the window's own glass (tags, global
// enabled, opaque-skip, ...) plus the subsurfaces:enabled kill switch — see
// CGlassDecoration::isGlassEnabled().
static bool subsurfaceGlassEnabledForWindow(const PHLWINDOW& window) {
    const auto& config = g_pGlobalState->config;
    if (!(config.subsurfacesEnabled && **config.subsurfacesEnabled))
        return false;
    if (!window)
        return false;

    auto* deco = glassDecorationFor(window);
    return deco && deco->isGlassEnabled();
}

static void hkRenderPassAdd(Render::CRenderPass* pass, UP<IPassElement>&& el) {
    // The hook has no context argument. Only intercept the pass belonging to
    // our scoped context (or the main monitor context); foreign captures may
    // build passes without going through our layer/decorations callbacks.
    if (pass != &g_pHyprRenderer->currentPass(VetroRender::context())) {
        callOriginalRenderPassAdd(pass, std::move(el));
        return;
    }
    // Hot path: every pass element of every kind (windows, layers, popups,
    // rects, cursors, snapshots...), on every monitor, every frame, funnels
    // through here — whether or not item glass is used anywhere. The
    // non-matching fast path must stay a couple of cheap branches, not a
    // cast chain or a fromResource/map lookup. Cheapest first: a plain enum
    // compare, before anything that calls into other systems.
    if (!el || el->type() != EK_SURFACE) {
        // a closing window's fadeout, which the genie draws instead
        if (el && el->type() == EK_TEXTURE && Motion::swallows(*el))
            return;
        callOriginalRenderPassAdd(pass, std::move(el));
        return;
    }

    // the window with the focus as it looks once its surface is drawn, kept
    // for the genie; a main surface goes on as Hyprland adds it
    if (auto keep = Motion::keeper(*el)) {
        callOriginalRenderPassAdd(pass, std::move(el));
        callOriginalRenderPassAdd(pass, std::move(keep));
        return;
    }

    // Only CSurfacePassElement reports EK_SURFACE. Bar popups are
    // independent of opt-in application subsurfaces.
    auto* surfaceEl = static_cast<CSurfacePassElement*>(el.get());
    if (surfaceEl->m_data.popup && glassBarPopup(pass, el, *surfaceEl))
        return;

    // Feature off (never enabled, or turned off this session): skip every
    // further check below, including the per-window glassDecorationFor()
    // lookup and any per-surface state map access — no item was ever
    // registered, so there is nothing further to look up.
    const auto& config = g_pGlobalState->config;
    if (!(config.subsurfacesEnabled && **config.subsurfacesEnabled)) {
        callOriginalRenderPassAdd(pass, std::move(el));
        return;
    }

    // Snapshots (closing-window/layer fade captures) start transparent/black —
    // sampling one as a background would bake that into the snapshot, same
    // reasoning as hkRenderLayer. A foreign render (overview/screencopy replay,
    // or one with its own render modifier already set) must not create or
    // touch any of our per-surface state either.
    if (VetroRender::context().m_renderingSnapshot || RenderGuards::isForeignRender()) {
        callOriginalRenderPassAdd(pass, std::move(el));
        return;
    }

    const auto& data      = surfaceEl->m_data;
    const auto  monitor   = data.pMonitor.lock();

    // Only a window's own non-main, non-popup child surfaces are candidates —
    // the window's main surface is the window itself (glassed by
    // CGlassDecoration already), and popups (menus, tooltips) are not items.
    if (data.mainSurface || data.popup || !data.pWindow || !data.surface || !monitor ||
        !subsurfaceGlassEnabledForWindow(data.pWindow)) {
        callOriginalRenderPassAdd(pass, std::move(el));
        return;
    }

    const auto wlSurface = Desktop::View::CWLSurface::fromResource(data.surface);
    if (!wlSurface || !wlSurface->m_hasBackgroundEffect || wlSurface->m_blurRegion.empty()) {
        // No longer eligible (effect object gone, or region cleared): drop any
        // existing state instead of leaving it to outlive the surface itself.
        g_pGlobalState->subsurfaceGlass.erase(WP<CWLSurfaceResource>(data.surface));
        callOriginalRenderPassAdd(pass, std::move(el));
        return;
    }

    // getTexBox() is exactly the box IPassElement::boundingBox() expects
    // (monitor-local logical, see SurfacePassElement.cpp) — capture it now,
    // before el's ownership moves into the pass below, and derive every other
    // coordinate family from it (see SubsurfaceGeometry.hpp).
    const CBox itemLogicalBox = surfaceEl->getTexBox();
    const auto pixelBox       = SubsurfaceGeometry::toPixelBox(itemLogicalBox, monitor);
    if (!pixelBox) {
        callOriginalRenderPassAdd(pass, std::move(el));
        return;
    }

    const CBox rawBox       = *pixelBox;
    const CBox transformBox = SubsurfaceGeometry::toTransformBox(rawBox, monitor);
    CRegion    region       = SubsurfaceGeometry::transformedItemBlurRegion(data.surface, rawBox, monitor);
    if (region.empty()) {
        // A background effect was declared but nothing is left to glass this
        // frame (e.g. an explicit empty region, or clipped fully outside the
        // subsurface's own committed size) — render the item exactly as
        // Hyprland would, and drop any existing state rather than let it
        // outlive the region that produced it.
        g_pGlobalState->subsurfaceGlass.erase(WP<CWLSurfaceResource>(data.surface));
        callOriginalRenderPassAdd(pass, std::move(el));
        return;
    }

    // Lazy per-surface state, keyed by a weak ref (see Globals.hpp) — pruned
    // once per monitor frame in onRenderStage(RENDER_BEGIN), not here: this
    // hook fires for every pass element in the frame and can't afford a map
    // sweep on each call.
    auto&                   states = g_pGlobalState->subsurfaceGlass;
    WP<CWLSurfaceResource>  key    = data.surface;
    auto                    it     = states.find(key);
    if (it == states.end())
        it = states.emplace(key, std::make_shared<CGlassSubsurfaceState>(key, data.pWindow)).first;

    const float alpha = std::clamp(data.alpha * data.fadeAlpha, 0.0f, 1.0f);

    // Pre-surface: sample+blur background, redirect currentFB → temp FBO.
    CGlassSubsurfacePassElement::SData preData{it->second, itemLogicalBox, transformBox, data.pMonitor, alpha};
    callOriginalRenderPassAdd(pass, makeUnique<CGlassSubsurfacePassElement>(preData));

    // The surface element itself: Hyprland's own draw() call renders it into
    // the temp FBO the pre-surface element just redirected currentFB to.
    callOriginalRenderPassAdd(pass, std::move(el));

    // Post-surface: restore currentFB, composite glass masked by the protocol
    // region with the item's own foreground (from the temp FBO) on top.
    CGlassSubsurfaceCompositeElement::SData postData{it->second, itemLogicalBox, rawBox, transformBox, std::move(region), data.pMonitor, alpha};
    callOriginalRenderPassAdd(pass, makeUnique<CGlassSubsurfaceCompositeElement>(postData));
}

// Only warn about the missing CRenderPass::add hook once config is actually
// loaded and the feature is turned on — called after every config reload so
// a user who enables subsurfaces later still gets told.
static void notifySubsurfaceHookFailure() {
    if (!g_pGlobalState || g_pGlobalState->renderPassAddHook || g_pGlobalState->subsurfaceHookFailureNotified)
        return;

    const auto& config = g_pGlobalState->config;
    if (!(config.subsurfacesEnabled && **config.subsurfacesEnabled))
        return;

    g_pGlobalState->subsurfaceHookFailureNotified = true;
    HyprlandAPI::addNotificationV2(PHANDLE, {
        {"text", std::string(g_pGlobalState->renderPassAddSymbolFound ?
            "[hyprglass] Could not hook CRenderPass::add (symbol found, hook failed — possibly already hooked by another plugin) — subsurface item glass disabled" :
            "[hyprglass] Could not hook CRenderPass::add (symbol not found) — subsurface item glass disabled")},
        {"time", (uint64_t)5000},
        {"color", CHyprColor{1.0, 0.8, 0.2, 1.0}},
    });
}

// Window glass samples a background Hyprland only composites while the shadow
// decoration is in the render pipeline: without it, it reads stale or black content.
static void ensureShadowsForWindowGlass() {
    if (!g_pGlobalState)
        return;

    const auto& config = g_pGlobalState->config;
    // enabled = 0 with hyprglass_enabled tags is a whitelist: it still needs shadows
    const bool windowGlassInUse = (config.enabled && **config.enabled) ||
        std::ranges::any_of(g_pGlobalState->decorations, [](const auto& decoration) {
            auto* glassDecoration = decoration.get();
            return glassDecoration && glassDecoration->isGlassEnabled();
        });
    if (!windowGlassInUse)
        return;

    const auto shadowEnabled = Config::mgr()->getConfigValue("decoration:shadow:enabled");
    if (!shadowEnabled.dataptr || !shadowEnabled.type)
        return;

    if (*shadowEnabled.type == typeid(Hyprlang::INT)) {
        if (!**reinterpret_cast<Hyprlang::INT* const*>(shadowEnabled.dataptr))
            HyprlandAPI::invokeHyprctlCommand("keyword", "decoration:shadow:enabled true");
    } else if (*shadowEnabled.type == typeid(Config::BOOL)) {
        // Lua config: set the value the way hl.config() does at runtime. hyprctl
        // eval would do the same but also clears the list hyprctl configerrors shows.
        auto* const shadow = *reinterpret_cast<Config::BOOL* const*>(shadowEnabled.dataptr);
        if (!*shadow) {
            *shadow = true;
            Config::Supplementary::refresher()->scheduleRefresh(Config::Supplementary::REFRESH_WINDOW_STATES);
        }
    }
}

// Deferred so the keyword never runs inside a config reload or a render pass
void scheduleShadowsForWindowGlass() {
    if (g_pGlobalState && g_pEventLoopManager)
        g_pGlobalState->shadowFixLock = g_pEventLoopManager->doLaterLock([] { ensureShadowsForWindowGlass(); });
}

// ── Hook target resolution ───────────────────────────────────────────────────

// Hyprland 0.57.1 symbols. Itanium mangling encodes the full signature, so a
// match is exactly the overload the hooks were written for.
namespace HookSymbols {
    inline constexpr auto RENDER_LAYER =
        "_ZN6Render13IHyprRenderer11renderLayerERNS_14CRenderContextEN9Hyprutils6Memory14CSharedPointerIN7Desktop4View13CLayerSurfaceEEENS5_IN7Monitor8CMonitorEEERKNSt6chrono10time_pointINSD_3_V212steady_clockENSD_8durationIlSt5ratioILl1ELl1000000000EEEEEEbbb";
    inline constexpr auto RENDER_PASS_ADD = "_ZN6Render11CRenderPass3addEON9Hyprutils6Memory14CUniquePointerI12IPassElementEE";
}

// dlsym first: findFunctionsByName() runs nm on the Hyprland binary, a fork from
// the compositor that slows down its startup. The dladdr check, against a
// function the Hyprland executable defines, rejects a same-named symbol from
// any other loaded object.
static void* resolveHyprlandFunction(const char* mangledName, const std::string& fallbackSearch, bool (*accept)(const SFunctionMatch&)) {
    Dl_info hyprland{};
    Dl_info symbol{};
    void*   address = dlsym(RTLD_DEFAULT, mangledName);
    if (address && dladdr(reinterpret_cast<void*>(&HyprlandAPI::findFunctionsByName), &hyprland) && dladdr(address, &symbol) && symbol.dli_fbase == hyprland.dli_fbase)
        return address;

    for (const auto& match : HyprlandAPI::findFunctionsByName(PHANDLE, fallbackSearch)) {
        if (accept(match))
            return match.address;
    }
    return nullptr;
}

APICALL EXPORT std::string PLUGIN_API_VERSION() {
    return HYPRLAND_API_VERSION;
}

// Internal linkage on purpose: never shared with another loaded file.
static bool s_instanceActive = false;

// Read by a later copy's LoadGuard::otherActiveCopyPath() through dlsym.
APICALL EXPORT bool hyprglass_instance_active() {
    return s_instanceActive;
}

// Returning normally keeps Hyprland from reporting a failed load: the copy
// stays listed, with the reason as its description. addNotification, not V2:
// V2 passes Hyprland types inside std::any.
static PLUGIN_DESCRIPTION_INFO pausedDescription(HANDLE handle, const LoadGuard::SVerdict& verdict) {
    HyprlandAPI::addNotification(handle, std::format("[{}] Paused: {}", PLUGIN_NAME, verdict.message), CHyprColor{1.0, 0.8, 0.2, 1.0}, 10000);
    return {std::string(PLUGIN_NAME), std::format("Paused ({}): {}", LoadGuard::reasonCode(verdict.reason), verdict.message), std::string(PLUGIN_AUTHOR),
            std::string(PLUGIN_VERSION)};
}

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    // Nothing that depends on Hyprland's internal layout may run before this.
    const auto verdict = LoadGuard::checkCompatibility(handle);
    if (verdict.reason != LoadGuard::EPauseReason::None) {
        if (!LoadGuard::skipRequested())
            return pausedDescription(handle, verdict);
        HyprlandAPI::addNotification(handle,
                                     std::format("[{}] {}: check skipped (HYPRGLASS_SKIP_VERSION_CHECK), Hyprland may crash", PLUGIN_NAME, verdict.message),
                                     CHyprColor{1.0, 0.8, 0.2, 1.0}, 10000);
    }

    if (const auto otherPath = LoadGuard::otherActiveCopyPath())
        return pausedDescription(handle, {.reason = LoadGuard::EPauseReason::Duplicate, .message = std::format("already loaded from {}", *otherPath)});

    PHANDLE          = handle;
    s_instanceActive = true;

    g_pGlobalState               = std::make_unique<SGlobalState>();
    g_pGlobalState->versionCheck = LoadGuard::checkResult(verdict);

    g_pGlobalState->listeners.push_back(Event::bus()->m_events.window.open.listen([&](PHLWINDOW w) {
        onNewWindow(w);
        Motion::onOpen(w);
    }));

    g_pGlobalState->listeners.push_back(Event::bus()->m_events.window.close.listen([&](PHLWINDOW w) {
        onCloseWindow(w);
        Motion::onClose(w);
    }));

    g_pGlobalState->listeners.push_back(Event::bus()->m_events.layer.closed.listen([&](PHLLS layerSurface) { clearLayerGlassOnClose(layerSurface); }));
    g_pGlobalState->listeners.push_back(Event::bus()->m_events.layer.opened.listen([&](PHLLS layerSurface) { onLayerOpened(layerSurface); }));

    g_pGlobalState->listeners.push_back(Event::bus()->m_events.monitor.removed.listen([](PHLMONITOR monitor) { onMonitorGone(monitor); }));
    g_pGlobalState->listeners.push_back(Event::bus()->m_events.monitor.destroyMon.listen([](PHLMONITOR monitor) { onMonitorGone(monitor); }));

    // Z-order / visibility changes invalidate layer glass caches on the affected monitor only.
    // Per-monitor to avoid triggering re-samples on idle monitors (feedback loop).
    auto bumpWindowMonitor = [&](PHLWINDOW w) {
        if (w) if (auto mon = w->m_monitor.lock()) g_pGlobalState->bumpSceneGeneration(mon);
    };
    // With the border made of glass (windows:border) the focused window is told
    // from the others by how its rim is lit, so the window that gains the focus
    // and the one that loses it are both drawn again.
    g_pGlobalState->listeners.push_back(Event::bus()->m_events.window.active.listen(
        [=](PHLWINDOW w, Desktop::eFocusReason) {
            bumpWindowMonitor(w);
            static PHLWINDOWREF lastFocused;
            if (const auto before = lastFocused.lock(); before && before != w) {
                if (auto* deco = glassDecorationFor(before))
                    deco->damageEntire();
            }
            if (w) {
                if (auto* deco = glassDecorationFor(w))
                    deco->damageEntire();
            }
            lastFocused = w;
        }));
    g_pGlobalState->listeners.push_back(Event::bus()->m_events.window.fullscreen.listen(
        [=](PHLWINDOW w) {
            bumpWindowMonitor(w);
            if (auto* deco = glassDecorationFor(w))
                deco->onFullscreenStateChanged();
        }));

    g_pGlobalState->listeners.push_back(Event::bus()->m_events.render.stage.listen(
        [](const Event::SRenderStageEvent& event) {
            if (event.stage == RENDER_POST) {
                onRenderStage(event.stage);
                Motion::onRenderPost(event.monitor);
                return;
            }
            if (!event.context) return;
            const VetroRender::Scope renderScope(event.context->get());
            onRenderStage(event.stage); }));
    g_pGlobalState->listeners.push_back(Event::bus()->m_events.render.pre.listen([](PHLMONITOR monitor) { Motion::onRenderPre(monitor); }));
    g_pGlobalState->listeners.push_back(Event::bus()->m_events.render.stage.listen([](const Event::SRenderStageEvent& event) {
            if (!event.context) return;
            const VetroRender::Scope renderScope(event.context->get());
            const auto stage = event.stage; Motion::onRenderStage(stage); }));

    // Which windows lie under a piece of glass: the frame's windows, in the order
    // Hyprland draws them (Beneath.hpp).
    g_pGlobalState->listeners.push_back(Event::bus()->m_events.render.stage.listen([](const Event::SRenderStageEvent& event) {
            if (!event.context) return;
            const VetroRender::Scope renderScope(event.context->get());
            const auto stage = event.stage;
        if (stage == RENDER_BEGIN)
            Beneath::beginFrame();
        else if (stage == RENDER_POST_WINDOW)
            Beneath::windowDrawn();
    }));

    // Render-order fingerprint: reset the running hash at RENDER_BEGIN, then at
    // RENDER_LAST_MOMENT compare it to last frame's and bump scene generation on
    // a change. Both fire inside renderMonitor() strictly before endRender() runs
    // the render pass, so a bump here reaches this same frame's resample checks.
    g_pGlobalState->listeners.push_back(Event::bus()->m_events.render.stage.listen(
        [](const Event::SRenderStageEvent& event) {
            if (!event.context) return;
            const VetroRender::Scope renderScope(event.context->get());
            const auto stage = event.stage;
            if (stage != RENDER_BEGIN)
                return;
            if (const auto monitor = VetroRender::context().m_data.pMonitor.lock())
                g_pGlobalState->renderFingerprints[monitor->m_id].runningHash = 0;
        }));
    g_pGlobalState->listeners.push_back(Event::bus()->m_events.render.stage.listen(
        [](const Event::SRenderStageEvent& event) {
            if (!event.context) return;
            const VetroRender::Scope renderScope(event.context->get());
            const auto stage = event.stage;
            if (stage != RENDER_LAST_MOMENT)
                return;
            const auto monitor = VetroRender::context().m_data.pMonitor.lock();
            if (!monitor)
                return;
            auto& fingerprint = g_pGlobalState->renderFingerprints[monitor->m_id];
            if (fingerprint.runningHash == fingerprint.lastHash)
                return;
            g_pGlobalState->bumpSceneGeneration(monitor);
            fingerprint.lastHash = fingerprint.runningHash;
        }));
    g_pGlobalState->listeners.push_back(Event::bus()->m_events.window.moveToWorkspace.listen(
        [=](PHLWINDOW w, PHLWORKSPACE) { bumpWindowMonitor(w); }));
    g_pGlobalState->listeners.push_back(Event::bus()->m_events.workspace.active.listen(
        [&](PHLWORKSPACE ws) {
            if (ws) if (auto mon = ws->m_monitor.lock()) g_pGlobalState->bumpSceneGeneration(mon);
        }));

    // Clear pending presets/layers before config re-parse, commit after
    g_pGlobalState->listeners.push_back(Event::bus()->m_events.config.preReload.listen([&]() {
        clearPendingPresets();
        clearPendingLayers();
        // the reload sets Hyprland's animations again, and the pace is laid on them after
        Motion::beforeReload();
    }));

    g_pGlobalState->listeners.push_back(Event::bus()->m_events.config.reloaded.listen([&]() {
        if (!g_pGlobalState)
            return;
        initConfigPointers(PHANDLE, g_pGlobalState->config);
        commitPendingPresets();
        parseLayerNamespaceFilters();
        commitPendingLayers(); // merge Lua layer() calls on top of string config
        validateConfig();
        // config values are only final here: Hyprland reloads the config after PLUGIN_INIT returns
        refreshSurfaceObserver();
        notifySubsurfaceHookFailure();
        // every reload restores the user's value
        scheduleShadowsForWindowGlass();
        // and reads the glass's tuning again, so `hyprctl reload` takes an edited file
        Tuning::load();
    }));


    registerConfig(PHANDLE);
    initConfigPointers(PHANDLE, g_pGlobalState->config);
    Diagnostics::registerHyprCtlCommand(PHANDLE);
    Motion::init();
    // before anything is drawn: the tuned glass reads it on its first frame
    Tuning::load();

    for (auto& window : Desktop::viewState()->windows()) {
        if (window->isHidden() || !window->mapped())
            continue;
        onNewWindow(window);
    }

    // Hook renderLayer for layer surface glass support
    // Fallback requires the 0.57 context-aware layer overload.
    void* const renderLayerAddress = resolveHyprlandFunction(HookSymbols::RENDER_LAYER, "renderLayer", [](const SFunctionMatch& match) {
        return match.demangled.contains("renderLayer(Render::CRenderContext&,") && match.demangled.contains("LayerSurface") && match.demangled.ends_with("bool, bool, bool)");
    });
    const bool renderLayerFound = renderLayerAddress != nullptr;
    if (renderLayerFound) {
        g_pGlobalState->renderLayerHook = HyprlandAPI::createFunctionHook(PHANDLE, renderLayerAddress, (void*)hkRenderLayer);
        // createFunctionHook succeeds even when another plugin already owns the
        // address; only hook() reports that, and m_original then stays null
        if (g_pGlobalState->renderLayerHook && !g_pGlobalState->renderLayerHook->hook()) {
            HyprlandAPI::removeFunctionHook(PHANDLE, g_pGlobalState->renderLayerHook);
            g_pGlobalState->renderLayerHook = nullptr;
        }
    }

    if (!g_pGlobalState->renderLayerHook) {
        HyprlandAPI::addNotificationV2(PHANDLE, {
            {"text", std::string(renderLayerFound ?
                "[hyprglass] Could not hook renderLayer (symbol found, hook failed — possibly already hooked by another plugin) — layer glass disabled" :
                "[hyprglass] Could not hook renderLayer (symbol not found) — layer glass disabled")},
            {"time", (uint64_t)5000},
            {"color", CHyprColor{1.0, 0.8, 0.2, 1.0}},
        });
    }

    // Hook CRenderPass::add for subsurface item glass support.
    // The fallback findFunctionsByName() greps the MANGLED symbol table (see
    // HyprlandAPI::findFunctionsByName, PluginAPI.cpp) — Itanium mangling has no
    // "::", so "CRenderPass::add" would never match there (only in the
    // demangled copy it separately keeps for the match's .demangled field).
    // "CRenderPass3add" is the mangled nested-name substring
    // (_ZN6Render11CRenderPass3addE...) and is confirmed unique in the running
    // binary; the demangled double-check below is what actually verifies it.
    void* const renderPassAddAddress = resolveHyprlandFunction(HookSymbols::RENDER_PASS_ADD, "CRenderPass3add", [](const SFunctionMatch& match) {
        return match.demangled.contains("CRenderPass::add") && match.demangled.contains("IPassElement");
    });
    if (renderPassAddAddress) {
        g_pGlobalState->renderPassAddHook = HyprlandAPI::createFunctionHook(PHANDLE, renderPassAddAddress, (void*)hkRenderPassAdd);
        if (g_pGlobalState->renderPassAddHook && !g_pGlobalState->renderPassAddHook->hook()) {
            HyprlandAPI::removeFunctionHook(PHANDLE, g_pGlobalState->renderPassAddHook);
            g_pGlobalState->renderPassAddHook = nullptr;
        }
    }

    // the failure notification waits for the config: see notifySubsurfaceHookFailure()
    g_pGlobalState->renderPassAddSymbolFound = renderPassAddAddress != nullptr;

    // No reloadConfig(): Hyprland reloads the config after every plugin load.
    // Until then the values parsed so far are committed here.
    initConfigPointers(PHANDLE, g_pGlobalState->config);
    commitPendingPresets();
    parseLayerNamespaceFilters();
    commitPendingLayers();
    validateConfig();
    refreshSurfaceObserver();
    notifySubsurfaceHookFailure();

    // Last: a PLUGIN_INIT that throws is unloaded without PLUGIN_EXIT, which
    // would leave the persistent helper calling back into this library.
    ItemHints::init();

    return {std::string(PLUGIN_NAME), std::string(PLUGIN_DESCRIPTION), std::string(PLUGIN_AUTHOR), std::string(PLUGIN_VERSION)};
}

APICALL EXPORT void PLUGIN_EXIT() {
    if (!s_instanceActive || !g_pGlobalState)
        return;
    s_instanceActive = false;

    // a pending callback would run after dlclose
    g_pGlobalState->shadowFixLock.reset();

    // Withdraws the global and clears every callback into this plugin before
    // anything else runs, since the helper library itself is never unloaded.
    ItemHints::exit();

    g_pGlobalState->listeners.clear();
    BackgroundDamageObserver::setEnabled(false);
    Diagnostics::unregisterHyprCtlCommand(PHANDLE);

    // drop the redirect and the sink's elements while the plugin is still mapped
    g_pGlobalState->dedupe.reset();

    VetroRender::context().m_pass.removeAllOfType("CGlassPassElement");
    VetroRender::context().m_pass.removeAllOfType("CGlassLayerPassElement");
    VetroRender::context().m_pass.removeAllOfType("CGlassLayerCompositeElement");
    VetroRender::context().m_pass.removeAllOfType("CGlassSubsurfacePassElement");
    VetroRender::context().m_pass.removeAllOfType("CGlassSubsurfaceCompositeElement");
    Backdrop::clear();
    // its transformers are in this library, and Hyprland's animations go back to the config's pace
    Motion::exit();

    Diagnostics::shutdown();

    for (auto& decoration : g_pGlobalState->decorations) {
        if (auto* deco = decoration.get())
            HyprlandAPI::removeWindowDecoration(PHANDLE, deco);
    }
    g_pGlobalState->decorations.clear();

    if (g_pGlobalState->renderLayerHook) {
        HyprlandAPI::removeFunctionHook(PHANDLE, g_pGlobalState->renderLayerHook);
        g_pGlobalState->renderLayerHook = nullptr;
    }

    if (g_pGlobalState->renderPassAddHook) {
        HyprlandAPI::removeFunctionHook(PHANDLE, g_pGlobalState->renderPassAddHook);
        g_pGlobalState->renderPassAddHook = nullptr;
    }

    // its callback is in this library: it must not fire after the unload
    if (g_pGlobalState->modelTimer) {
        if (g_pEventLoopManager)
            g_pEventLoopManager->removeTimer(g_pGlobalState->modelTimer);
        g_pGlobalState->modelTimer.reset();
    }

    g_pGlobalState->layerSurfaces.clear();
    g_pGlobalState->subsurfaceGlass.clear();
    g_pGlobalState->meniscusScratch.release();
    g_pGlobalState->meniscusPrograms.destroy();
    g_pGlobalState->shaderManager.destroy();
    g_pGlobalState.reset();
}
