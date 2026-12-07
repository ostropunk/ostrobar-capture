// ostrobar-capture: leave chosen layers out of screen captures, instead of the black box
// Hyprland's own `no_screen_share` draws over them.
//
// Hyprland copies the finished picture of a monitor for a capture (screenshots, recordings, the
// portal's screen sharing: OBS, calls, browsers) and paints black over every layer with the layer
// rule `no_screen_share`. With this plugin, while such a layer is on the captured monitor, the
// frame for the capture is drawn anew instead, with those layers skipped: Hyprland's own path for
// workspace captures (CRenderContext::m_renderingCapture), used for the whole monitor. Windows
// with `no_screen_share` keep their black box, as before. Nothing changes on the screen itself, and
// nothing changes while no such layer is there.
//
// Which layers: Hyprland's layer rule, e.g. for ostrobar's bar
//   hl.layer_rule({ name = "ostrobar-no-capture", match = { namespace = "^ostrobar$" }, no_screen_share = true })
// (ostrobar sets and clears it itself, by its setting).
//
// Built against one Hyprland version (its headers): rebuild after each Hyprland update.

// (the standard headers first: they mustn't see the access trick below)
#include <any>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#define private public
#define protected public
#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/managers/screenshare/ScreenshareManager.hpp>
#include <hyprland/src/pointer/PointerManager.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/render/pass/RectPassElement.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/workspace/HLWorkspace.hpp>
#include <hyprland/src/desktop/state/LayerState.hpp>
#include <hyprland/src/desktop/state/WindowState.hpp>
#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/desktop/view/window/WindowPresentation.hpp>
#include <hyprland/src/managers/fullscreen/FullscreenController.hpp>
#undef private
#undef protected

using namespace Screenshare;
using namespace Desktop::View;

inline HANDLE         PHANDLE      = nullptr;
inline CFunctionHook* g_renderHook = nullptr;
using origRenderMonitor             = void (*)(CScreenshareFrame*, Render::CRenderContext&);

// a layer this capture leaves out is on this monitor (mapped, seen)
static bool skippedLayerOn(PHLMONITOR mon) {
    for (auto const& l : Desktop::layerState()->layers()) {
        if (!l || !l->m_ruleApplicator->noScreenShare().valueOrDefault())
            continue;
        if (!l->mapped() || !l->alphaNonZero())
            continue;
        if (l->m_monitor.lock() == mon)
            return true;
    }
    return false;
}

// the black boxes Hyprland draws for windows with no_screen_share (as in CScreenshareFrame::renderMonitor)
static void blackOutWindows(CScreenshareFrame* frame, Render::CRenderContext& ctx, PHLMONITOR mon) {
    // (a weak pointer over the manager's unique one: used as Hyprland does, never locked: locking asserts)
    const auto session = frame->m_session.get();
    for (auto const& w : Desktop::windowState()->windows()) {
        if (!w->m_ruleApplicator->noScreenShare().valueOrDefault() || !g_pHyprRenderer->shouldRenderWindow(w, mon) || w->isHidden())
            continue;
        const auto ws           = w->m_workspace;
        const auto renderOffset = ws && !(w->m_state & WINDOW_STATE_PINNED) ? ws->m_renderOffset->value() : Vector2D{};
        const auto size         = w->size(Desktop::View::IGeometric::GEOMETRIC_CURRENT);
        const auto pos          = w->position(Desktop::View::IGeometric::GEOMETRIC_CURRENT) + renderOffset;
        const auto box = CBox{pos.x, pos.y, std::max(size.x, 5.0), std::max(size.y, 5.0)}.translate(-mon->m_position).scale(mon->m_scale).translate(-session->m_captureBox.pos());
        const bool dontRound = session->m_captureBox.pos() != Vector2D() || Fullscreen::controller()->isFullscreen(w, Fullscreen::FSMODE_FULLSCREEN);
        g_pHyprRenderer->draw(ctx,
                              CRectPassElement::SRectData{
                                  .box           = box,
                                  .color         = Colors::BLACK,
                                  .round         = dontRound ? Math::SCornerRadii(0) : w->presentation().rounding() * mon->m_scale,
                                  .roundingPower = dontRound ? 2.0f : w->presentation().roundingPower(),
                              },
                              box);
    }
}

static void hkRenderMonitor(CScreenshareFrame* frame, Render::CRenderContext& ctx) {
    // (a weak pointer over the manager's unique one: used as Hyprland does, never locked: locking asserts)
    const auto session = frame->m_session.get();
    const auto mon     = session ? session->monitor() : nullptr;
    // only a whole monitor (regions: as Hyprland does, for now), and only while a skipped layer is there
    if (!session || !mon || session->m_type != SHARE_MONITOR || frame->done() || !mon->m_activeWorkspace || !skippedLayerOn(mon)) {
        ((origRenderMonitor)g_renderHook->m_original)(frame, ctx);
        return;
    }

    const auto NOW = Time::steadyNow();
    ctx.m_data.fbSize          = frame->m_bufferSize;
    ctx.m_data.transformDamage = false;
    ctx.m_data.noSimplify      = true;
    ctx.m_data.damage          = CRegion{0, 0, frame->m_bufferSize.x, frame->m_bufferSize.y};   // the whole frame, whatever changed
    g_pHyprRenderer->setViewport(0, 0, frame->m_bufferSize.x, frame->m_bufferSize.y);

    // the monitor drawn anew, the layers with no_screen_share skipped (Hyprland's capture flag)
    const bool wasCapture  = ctx.m_renderingCapture;
    ctx.m_renderingCapture = true;
    g_pHyprRenderer->startRenderPass(ctx);
    g_pHyprRenderer->renderAllClientsForWorkspace(ctx, mon, mon->m_activeWorkspace, NOW);
    ctx.m_renderingCapture = wasCapture;

    blackOutWindows(frame, ctx, mon);

    if (frame->m_overlayCursor) {
        CRegion  fakeDamage = {0, 0, frame->m_bufferSize.x, frame->m_bufferSize.y};
        Vector2D cursorPos  = Pointer::mgr()->untransformedPosition() - mon->m_position;
        Pointer::mgr()->renderSoftwareCursorsFor(ctx, mon, NOW, fakeDamage, cursorPos, true);
    }
}

APICALL EXPORT std::string PLUGIN_API_VERSION() {
    return HYPRLAND_API_VERSION;
}

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    PHANDLE = handle;

    // built against this Hyprland's headers, or not at all
    const std::string HASH = __hyprland_api_get_hash();
    if (HASH != __hyprland_api_get_client_hash()) {
        // (built against another Hyprland's headers: after a Hyprland update. Not an error, the next
        // build fixes it; ostrobar builds it again as it starts, a moment after this): said calmly
        HyprlandAPI::addNotification(PHANDLE, "[ostrobar-capture] needs a rebuild after the Hyprland update (ostrobar does it as it starts; else: make)",
                                     CHyprColor{0.55, 0.7, 0.85, 1.0}, 5000);
        throw std::runtime_error("[ostrobar-capture] version mismatch");
    }

    const auto found = HyprlandAPI::findFunctionsByName(PHANDLE, "renderMonitor");
    void*      at    = nullptr;
    for (auto const& f : found)
        if (f.demangled.find("CScreenshareFrame::renderMonitor(") != std::string::npos) {
            at = f.address;
            break;
        }
    if (!at)
        throw std::runtime_error("[ostrobar-capture] CScreenshareFrame::renderMonitor not found");

    g_renderHook = HyprlandAPI::createFunctionHook(PHANDLE, at, (void*)&hkRenderMonitor);
    if (!g_renderHook || !g_renderHook->hook())
        throw std::runtime_error("[ostrobar-capture] couldn't hook renderMonitor");

    return {"ostrobar-capture", "Leaves layers with no_screen_share out of screen captures (instead of a black box)", "ostropunk", "0.1"};
}

APICALL EXPORT void PLUGIN_EXIT() {
    // the hooks are removed by Hyprland with the plugin
}
