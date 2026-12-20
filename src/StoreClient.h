#pragma once
// ─────────────────────────────────────────────────────────────────────────────
// StoreClient — facade for the Node.js backend premium store.
// Handles JWT login, catalog (/store), gems/inventory/boosts (/me), gem item
// purchases (/store/buy-item), and Stripe Checkout launch (/store/buy-gems).
// All network I/O runs on a single persistent background worker thread; UI
// reads state through mutex-protected getters.
// ─────────────────────────────────────────────────────────────────────────────
#include <string>
#include <vector>
#include <deque>
#include <functional>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <thread>
#include <cstdint>

struct PremiumItem          { std::string id, name, type; int gems = 0; };
struct GemPack              { std::string id; int gems = 0; double priceBRL = 0.0; };
struct OnlineLeaderboardRow { std::string name; std::string date; int wave = 0; int kills = 0; int score = 0; };

class StoreClient {
public:
    std::string host      = "127.0.0.1";
    int         port      = 9000;
    // Route prefix behind nginx gateway (/api). Empty = direct game-server.
    std::string apiPrefix = "";
    bool        useTls    = false;   // HTTPS (WinHTTP)

    ~StoreClient();

    // Stops the worker thread cleanly, drops queued tasks, and joins.
    void shutdown();

    // JWT token obtained at login (also used by NetClient WS handshake).
    std::string token() const;

    // Async operations (enqueued onto the single persistent worker thread).
    void loginAsync(const std::string& email, const std::string& password); // POST /auth/login -> token+id, then GET /me
    void fetchStoreAsync();                       // GET  /store
    void refreshAsync();                          // GET  /me
    void buyItemAsync(const std::string& itemId); // POST /store/buy-item
    void buyGemsAsync(const std::string& packId); // POST /store/buy-gems -> Stripe Checkout URL
    void submitLeaderboardAsync(const std::string& date, int mode, int wave, int kills, int score); // POST /leaderboard
    void fetchDailyLeaderboardAsync(const std::string& date = "", int mode = 3);                    // GET  /leaderboard/daily

    // ── Thread-safe UI getters ───────────────────────────────────────────────
    bool                              loggedIn()         const { return logged_.load(); }
    bool                              busy()             const { return busy_.load(); }
    std::string                       userId()           const;
    int                               gems()             const;
    int                               invSlots()         const;
    bool                              xpBoostActive()    const;
    std::vector<PremiumItem>          items()            const;
    std::vector<GemPack>              packs()            const;
    std::vector<OnlineLeaderboardRow> dailyLeaderboard() const;
    std::string                       lastMessage()      const;
    bool                              ownsItem(const std::string& id) const;

private:
    mutable std::mutex                mtx_;
    std::condition_variable           cv_;
    std::thread                       worker_;
    std::deque<std::function<void()>> tasks_;
    bool                              stopping_ = false;

    std::string              token_;
    std::string              playerId_;
    std::atomic<bool>        logged_{false};
    std::atomic<bool>        busy_{false};
    int                      gems_          = 0;
    int                      invSlots_      = 40;
    bool                     xpBoostActive_ = false;
    int64_t                  xpBoostUntil_  = 0; // epoch ms (or seconds if <= 1e11)
    std::vector<PremiumItem>          items_;
    std::vector<GemPack>              packs_;
    std::vector<OnlineLeaderboardRow> dailyLeaderboard_;
    std::vector<std::string>          inventory_;
    std::string              msg_;

    void setMsg(const std::string& m);
    void enqueueTask(std::function<void()> task);
    void workerLoop();
    void applyMePayload(const std::string& body);
};
