#include "SteamIntegration.h"

#ifdef USE_STEAMWORKS
  #include "steam/steam_api.h"
#endif

namespace SteamIntegration {

namespace {
bool g_initialized = false;
bool g_overlayOpen = false;
constexpr size_t kMaxCloudFileSize = 100u * 1024u * 1024u; // 100 MiB safety cap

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

bool isAvailable() {
    return g_initialized;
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

void setRichPresence(const std::string& key, const std::string& value) {
#ifdef USE_STEAMWORKS
    if (g_initialized && SteamFriends() && !key.empty()) {
        SteamFriends()->SetRichPresence(key.c_str(), value.c_str());
    }
#else
    (void)key;
    (void)value;
#endif
}

bool cloudWrite(const std::string& filename, const std::string& data) {
#ifdef USE_STEAMWORKS
    if (!g_initialized || !SteamRemoteStorage()) return false;
    if (filename.empty() || data.size() > kMaxCloudFileSize) return false;
    return SteamRemoteStorage()->FileWrite(
        filename.c_str(),
        data.data(),
        static_cast<int32>(data.size())
    );
#else
    (void)filename;
    (void)data;
    return false;
#endif
}

bool cloudRead(const std::string& filename, std::string& out) {
#ifdef USE_STEAMWORKS
    if (!g_initialized || !SteamRemoteStorage()) return false;
    if (filename.empty()) return false;
    if (!SteamRemoteStorage()->FileExists(filename.c_str())) return false;
    const int32 size = SteamRemoteStorage()->GetFileSize(filename.c_str());
    if (size < 0 || static_cast<size_t>(size) > kMaxCloudFileSize) return false;
    if (size == 0) {
        out.clear();
        return true;
    }
    std::string buffer(static_cast<size_t>(size), '\0');
    const int32 read = SteamRemoteStorage()->FileRead(filename.c_str(), buffer.data(), size);
    if (read != size) return false;
    out.swap(buffer);
    return true;
#else
    (void)filename;
    (void)out;
    return false;
#endif
}

} // namespace SteamIntegration
