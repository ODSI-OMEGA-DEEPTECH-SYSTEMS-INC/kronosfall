#include "SteamIntegration.h"

#ifdef USE_STEAMWORKS
  #include "steam/steam_api.h"
#endif

namespace SteamIntegration {

namespace {
bool g_initialized = false;
bool g_overlayOpen = false;

#ifdef USE_STEAMWORKS
class OverlayListener {
public:
    STEAM_CALLBACK(OverlayListener, onOverlayActivated, GameOverlayActivated_t) {
        if (pParam) g_overlayOpen = (pParam->m_bActive != 0);
    }
};
OverlayListener* g_overlayListener = nullptr;
#endif
} // namespace

bool init(uint32_t appId) {
#ifdef USE_STEAMWORKS
    if (g_initialized) return true;
    if (appId != 0 && SteamAPI_RestartAppIfNecessary(appId)) {
        return false;
    }
    if (!SteamAPI_Init()) {
        return false;
    }
    g_initialized = true;
    g_overlayOpen = false;
    if (!g_overlayListener) g_overlayListener = new OverlayListener();
    return true;
#else
    (void)appId;
    return false;
#endif
}

void shutdown() {
#ifdef USE_STEAMWORKS
    if (!g_initialized) return;
    delete g_overlayListener;
    g_overlayListener = nullptr;
    g_overlayOpen = false;
    SteamAPI_Shutdown();
    g_initialized = false;
#endif
}

void runCallbacks() {
#ifdef USE_STEAMWORKS
    if (g_initialized) SteamAPI_RunCallbacks();
#endif
}

void unlockAchievement(const std::string& id) {
#ifdef USE_STEAMWORKS
    if (g_initialized && SteamUserStats() && !id.empty()) {
        SteamUserStats()->SetAchievement(id.c_str());
        SteamUserStats()->StoreStats();
    }
#else
    (void)id;
#endif
}

std::string playerName() {
#ifdef USE_STEAMWORKS
    if (g_initialized && SteamFriends()) {
        const char* name = SteamFriends()->GetPersonaName();
        if (name && name[0] != '\0') return std::string(name);
    }
#endif
    return "Operator";
}

bool overlayActive() {
#ifdef USE_STEAMWORKS
    return g_initialized && g_overlayOpen;
#else
    return false;
#endif
}

} // namespace SteamIntegration
