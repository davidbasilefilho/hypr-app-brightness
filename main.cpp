#include <algorithm>
#include <stdexcept>

#include <hyprland/src/desktop/view/WLSurface.hpp>
#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/helpers/cm/ColorManagement.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/protocols/ColorManagement.hpp>
#include <hyprland/src/protocols/core/Compositor.hpp>
#include <hyprland/src/protocols/core/Subcompositor.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/state/MonitorState.hpp>

using namespace NColorManagement;

inline HANDLE         PHANDLE                = nullptr;
inline CFunctionHook* g_pPreferredImageDescr = nullptr;
inline CFunctionHook* g_pUnmodifiedCopy      = nullptr;
inline CFunctionHook* g_pCMSettings          = nullptr;
typedef PImageDescription (*origGetPreferredImageDescription)(CWLSurfaceResource*);
typedef bool (*origNeedsUnmodifiedCopy)(Monitor::CMonitor*);
// The three void* are objects passed by address. Hyprland may leave the last one unset, so they are only handed on.
typedef Render::SCMSettings (*origGetCMSettings)(Render::IHyprRenderer*, Render::CRenderContext&, void*, void*, void*, bool, float, int, bool);

// Do NOT change this function.
APICALL EXPORT std::string PLUGIN_API_VERSION() {
    return HYPRLAND_API_VERSION;
}

// The monitor whose description Hyprland gives to a surface. It has to be the same choice, because a window that is not
// shown yet or is hidden is on no output, and apps often ask only then.
static PHLMONITOR preferredMonitor(CWLSurfaceResource* surface) {
    auto parent = surface->m_self;
    if (parent->m_role->role() == SURFACE_ROLE_SUBSURFACE) {
        const auto SUBSURFACE = static_cast<CSubsurfaceRole*>(parent->m_role.get())->m_subsurface.lock();
        parent                = SUBSURFACE ? SUBSURFACE->t1Parent() : nullptr;
    }

    if (parent && parent->m_enteredOutputs.size() == 1)
        return parent->m_enteredOutputs[0].lock();

    const auto WINDOW = surface->m_hlSurface ? Desktop::View::CWindow::fromView(surface->m_hlSurface->view()) : nullptr;
    if (WINDOW && WINDOW->m_monitor)
        return WINDOW->m_monitor.lock();

    const auto& monitors = State::monitorState()->monitors();
    return monitors.size() == 1 ? monitors[0] : nullptr;
}

// Hyprland draws SDR windows at sdr_max_luminance, but tells apps on an HDR monitor that white is always 203 nits.
// Chromium draws its pages at the value it is told, so hand it the one the rest of the desktop uses.
PImageDescription hkGetPreferredImageDescription(CWLSurfaceResource* thisptr) {
    auto description = (*(origGetPreferredImageDescription)g_pPreferredImageDescr->m_original)(thisptr);

    if (!description || description->value().transferFunction != CM_TRANSFER_FUNCTION_ST2084_PQ)
        return description;

    const auto PMONITOR = preferredMonitor(thisptr);

    if (!PMONITOR || PMONITOR->m_sdrMaxLuminance <= 0)
        return description;

    auto luminances      = description->value().luminances;
    luminances.reference = std::min<uint32_t>(PMONITOR->m_sdrMaxLuminance, luminances.max);
    return description->with(luminances);
}

static bool isHDR(const Monitor::CMonitor* monitor) {
    return monitor && monitor->m_sdrMaxLuminance > 0 && monitor->m_imageDescription && monitor->m_imageDescription->value().transferFunction == CM_TRANSFER_FUNCTION_ST2084_PQ;
}

// For screenshots Hyprland blends the desktop a second time, in SDR. Translucent parts come out lighter there than on
// the screen, so take the screenshot from the picture that goes to the screen instead.
bool hkNeedsUnmodifiedCopy(Monitor::CMonitor* thisptr) {
    return !isHDR(thisptr) && (*(origNeedsUnmodifiedCopy)g_pUnmodifiedCopy->m_original)(thisptr);
}

// Hyprland turns HDR into SDR for a screenshot as if white were 80 nits. On this monitor white is sdr_max_luminance.
Render::SCMSettings hkGetCMSettings(Render::IHyprRenderer* thisptr, Render::CRenderContext& ctx, void* source, void* target, void* surface, bool modifySDR, float sdrMinLuminance,
                                    int sdrMaxLuminance, bool shouldUseSurface) {
    auto       settings = (*(origGetCMSettings)g_pCMSettings->m_original)(thisptr, ctx, source, target, surface, modifySDR, sdrMinLuminance, sdrMaxLuminance, shouldUseSurface);

    const auto PMONITOR = ctx.m_data.pMonitor.lock();
    const bool FROMHDR =
        settings.sourceTF == CM_TRANSFER_FUNCTION_ST2084_PQ || settings.sourceTF == CM_TRANSFER_FUNCTION_LINEAR || settings.sourceTF == CM_TRANSFER_FUNCTION_EXT_LINEAR;
    const bool TOSDR = settings.targetTF == CM_TRANSFER_FUNCTION_SRGB || settings.targetTF == CM_TRANSFER_FUNCTION_GAMMA22;

    if (!FROMHDR || !TOSDR || !isHDR(PMONITOR.get()))
        return settings;

    settings.dstTFRange   = {.min = PMONITOR->m_sdrMinLuminance, .max = static_cast<float>(PMONITOR->m_sdrMaxLuminance)};
    settings.needsTonemap = false;
    return settings;
}

static void fail(const std::string& reason) {
    HyprlandAPI::addNotification(PHANDLE, "[hypr-app-brightness] " + reason, CHyprColor{1.0, 0.2, 0.2, 1.0}, 10000);
    throw std::runtime_error("[hypr-app-brightness] " + reason);
}

static CFunctionHook* attach(const std::string& name, const std::string& owner, void* replacement) {
    for (const auto& fn : HyprlandAPI::findFunctionsByName(PHANDLE, name)) {
        if (!fn.demangled.contains(owner))
            continue;

        if (auto* hook = HyprlandAPI::createFunctionHook(PHANDLE, fn.address, replacement); hook && hook->hook())
            return hook;
    }

    fail("Could not attach to Hyprland's " + name);
    return nullptr;
}

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    PHANDLE = handle;

    if (std::string{__hyprland_api_get_hash()} != __hyprland_api_get_client_hash())
        fail("Built for another version of Hyprland, build it again");

    g_pPreferredImageDescr = attach("getPreferredImageDescription", "CWLSurfaceResource::", (void*)::hkGetPreferredImageDescription);
    g_pUnmodifiedCopy      = attach("needsUnmodifiedCopy", "CMonitor::", (void*)::hkNeedsUnmodifiedCopy);
    g_pCMSettings          = attach("getCMSettings", "IHyprRenderer::", (void*)::hkGetCMSettings);

    // Apps that were open before the plugin have the old answer. This tells them to ask again.
    if (PROTO::colorManagement)
        PROTO::colorManagement->recheckFeedbacks();

    return {"hypr-app-brightness", "Shows Chromium and Electron apps as bright as the rest of the desktop in HDR", "davidbasilefilho", "0.1"};
}

APICALL EXPORT void PLUGIN_EXIT() {
    ;
}
