#include <algorithm>
#include <stdexcept>

#include <hyprland/src/helpers/cm/ColorManagement.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/protocols/core/Compositor.hpp>

using namespace NColorManagement;

inline HANDLE         PHANDLE                = nullptr;
inline CFunctionHook* g_pPreferredImageDescr = nullptr;
typedef PImageDescription (*origGetPreferredImageDescription)(CWLSurfaceResource*);

// Do NOT change this function.
APICALL EXPORT std::string PLUGIN_API_VERSION() {
    return HYPRLAND_API_VERSION;
}

// Hyprland draws SDR windows at sdr_max_luminance, but tells apps on an HDR monitor that white is always 203 nits.
// Chromium draws its pages at the value it is told, so hand it the one the rest of the desktop uses.
PImageDescription hkGetPreferredImageDescription(CWLSurfaceResource* thisptr) {
    auto description = (*(origGetPreferredImageDescription)g_pPreferredImageDescr->m_original)(thisptr);

    if (!description || description->value().transferFunction != CM_TRANSFER_FUNCTION_ST2084_PQ || thisptr->m_enteredOutputs.size() != 1)
        return description;

    const auto PMONITOR = thisptr->m_enteredOutputs[0].lock();

    if (!PMONITOR || PMONITOR->m_sdrMaxLuminance <= 0)
        return description;

    auto luminances      = description->value().luminances;
    luminances.reference = std::min<uint32_t>(PMONITOR->m_sdrMaxLuminance, luminances.max);
    return description->with(luminances);
}

static void fail(const std::string& reason) {
    HyprlandAPI::addNotification(PHANDLE, "[hypr-app-brightness] " + reason, CHyprColor{1.0, 0.2, 0.2, 1.0}, 10000);
    throw std::runtime_error("[hypr-app-brightness] " + reason);
}

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    PHANDLE = handle;

    if (std::string{__hyprland_api_get_hash()} != __hyprland_api_get_client_hash())
        fail("Built for another version of Hyprland, build it again");

    for (const auto& fn : HyprlandAPI::findFunctionsByName(PHANDLE, "getPreferredImageDescription")) {
        if (!fn.demangled.contains("CWLSurfaceResource::"))
            continue;

        g_pPreferredImageDescr = HyprlandAPI::createFunctionHook(PHANDLE, fn.address, (void*)::hkGetPreferredImageDescription);
        break;
    }

    if (!g_pPreferredImageDescr || !g_pPreferredImageDescr->hook())
        fail("Could not attach to Hyprland");

    return {"hypr-app-brightness", "Shows Chromium and Electron apps as bright as the rest of the desktop in HDR", "davidbasilefilho", "0.1"};
}

APICALL EXPORT void PLUGIN_EXIT() {
    ;
}
