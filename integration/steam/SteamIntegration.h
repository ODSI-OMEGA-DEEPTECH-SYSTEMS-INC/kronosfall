#pragma once
// ─────────────────────────────────────────────────────────────────────────────
// Steamworks integration wrapper. When USE_STEAMWORKS is defined and the
// Steamworks SDK is linked, all calls route to the live Steamworks API.
// Without USE_STEAMWORKS, every call compiles as a safe offline no-op.
// ─────────────────────────────────────────────────────────────────────────────
#include <cstdint>
#include <string>

namespace SteamIntegration {
    bool init(uint32_t appId = 0);    // SteamAPI_RestartAppIfNecessary + SteamAPI_Init
    void shutdown();                  // SteamAPI_Shutdown
    void runCallbacks();              // call every frame
    bool isAvailable();               // true when Steamworks initialized successfully
    void unlockAchievement(const std::string& id);
    std::string playerName();         // Steam persona name (null-safe)
    bool overlayActive();             // true while Steam Overlay is currently open
    void setRichPresence(const std::string& key, const std::string& value);
    bool cloudWrite(const std::string& filename, const std::string& data);
    bool cloudRead(const std::string& filename, std::string& out);
}
