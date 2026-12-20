#include "StoreClient.h"
#include "HttpClient.h"
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <nlohmann/json.hpp>   // vendored in third_party/nlohmann/json.hpp

namespace {

static constexpr size_t MAX_TASK_QUEUE = 64;

nlohmann::json jParse(const std::string& body) {
    return nlohmann::json::parse(body, nullptr, false);
}

std::string jStr(const nlohmann::json& j, const char* key) {
    auto it = j.find(key);
    return (it != j.end() && it->is_string()) ? it->get<std::string>() : std::string();
}

double jNum(const nlohmann::json& j, const char* key) {
    auto it = j.find(key);
    return (it != j.end() && it->is_number()) ? it->get<double>() : 0.0;
}

bool hasKey(const nlohmann::json& j, const char* key) {
    return j.find(key) != j.end();
}

std::vector<std::string> jStrArray(const nlohmann::json& j, const char* key) {
    std::vector<std::string> out;
    auto it = j.find(key);
    if (it != j.end() && it->is_array()) {
        for (const auto& e : *it) {
            if (e.is_string()) out.push_back(e.get<std::string>());
        }
    }
    return out;
}

// Strict allowlist for Stripe Checkout URLs + character safety checks.
bool isAllowedCheckoutUrl(const std::string& url) {
    bool allowedHost = url.rfind("https://checkout.stripe.com/", 0) == 0 ||
                       url.rfind("https://buy.stripe.com/", 0) == 0;
    if (!allowedHost) return false;
    for (unsigned char c : url) {
        if (c <= 0x20 || c == 0x7f) return false;
        if (c == '"' || c == '\'' || c == '\\' || c == '<' || c == '>' || c == '`') return false;
    }
    return true;
}

struct BusyGuard {
    std::atomic<bool>* flag;
    explicit BusyGuard(std::atomic<bool>* f) : flag(f) {}
    ~BusyGuard() { if (flag) flag->store(false); }
};

} // namespace

// ── Worker thread lifecycle ──────────────────────────────────────────────────

StoreClient::~StoreClient() {
    shutdown();
}

void StoreClient::shutdown() {
    std::thread toJoin;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        stopping_ = true;
        tasks_.clear();
        if (worker_.joinable()) toJoin = std::move(worker_);
    }
    cv_.notify_all();
    if (toJoin.joinable()) toJoin.join();
    busy_.store(false);
}

void StoreClient::enqueueTask(std::function<void()> task) {
    if (!task) return;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        if (stopping_) return;
        if (tasks_.size() >= MAX_TASK_QUEUE) return;
        if (!worker_.joinable()) {
            worker_ = std::thread(&StoreClient::workerLoop, this);
        }
        tasks_.push_back(std::move(task));
    }
    cv_.notify_one();
}

void StoreClient::workerLoop() {
    for (;;) {
        std::function<void()> task;
        {
            std::unique_lock<std::mutex> lk(mtx_);
            cv_.wait(lk, [this]() { return stopping_ || !tasks_.empty(); });
            if (stopping_ && tasks_.empty()) return;
            task = std::move(tasks_.front());
            tasks_.pop_front();
        }
        try {
            if (task) task();
        } catch (...) {
            // Keep the persistent worker alive across unexpected exceptions.
        }
    }
}

void StoreClient::setMsg(const std::string& m) {
    std::lock_guard<std::mutex> lk(mtx_);
    msg_ = m;
}

void StoreClient::applyMePayload(const std::string& body) {
    nlohmann::json j = jParse(body);
    if (j.is_discarded() || !j.is_object()) return;

    std::lock_guard<std::mutex> lk(mtx_);
    std::string id = jStr(j, "id");
    if (!id.empty()) playerId_ = id;

    if (hasKey(j, "gems") && j["gems"].is_number()) {
        gems_ = static_cast<int>(j["gems"].get<double>());
    }
    if (hasKey(j, "inventory") && j["inventory"].is_array()) {
        inventory_ = jStrArray(j, "inventory");
    }
    if (hasKey(j, "invSlots") && j["invSlots"].is_number()) {
        int slots = static_cast<int>(j["invSlots"].get<double>());
        if (slots > 0) invSlots_ = slots;
    } else if (hasKey(j, "inv_slots") && j["inv_slots"].is_number()) {
        int slots = static_cast<int>(j["inv_slots"].get<double>());
        if (slots > 0) invSlots_ = slots;
    }
    if (hasKey(j, "xpBoostActive") && j["xpBoostActive"].is_boolean()) {
        xpBoostActive_ = j["xpBoostActive"].get<bool>();
    }
    if (hasKey(j, "xpBoostUntil") && j["xpBoostUntil"].is_number()) {
        double rawUntil = j["xpBoostUntil"].get<double>();
        xpBoostUntil_ = (rawUntil > 0.0) ? static_cast<int64_t>(rawUntil) : 0;
    }
}

// ── Thread-safe UI getters ───────────────────────────────────────────────────

std::string StoreClient::userId() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return playerId_;
}

int StoreClient::gems() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return gems_;
}

int StoreClient::invSlots() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return invSlots_;
}

bool StoreClient::xpBoostActive() const {
    std::lock_guard<std::mutex> lk(mtx_);
    if (xpBoostUntil_ > 0) {
        int64_t nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        int64_t untilMs = (xpBoostUntil_ > 100000000000LL)
                        ? xpBoostUntil_
                        : (xpBoostUntil_ * 1000LL);
        return untilMs > nowMs;
    }
    return xpBoostActive_;
}

std::vector<PremiumItem> StoreClient::items() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return items_;
}

std::vector<GemPack> StoreClient::packs() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return packs_;
}

std::vector<OnlineLeaderboardRow> StoreClient::dailyLeaderboard() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return dailyLeaderboard_;
}

std::string StoreClient::lastMessage() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return msg_;
}

bool StoreClient::ownsItem(const std::string& id) const {
    std::lock_guard<std::mutex> lk(mtx_);
    for (const auto& i : inventory_) {
        if (i == id) return true;
    }
    return false;
}

std::string StoreClient::token() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return token_;
}

// ── Async store operations ───────────────────────────────────────────────────

void StoreClient::loginAsync(const std::string& email, const std::string& password) {
    std::string h = host, pre = apiPrefix, em = email, pw = password;
    int p = port;
    bool tls = useTls;
    enqueueTask([this, h, p, tls, pre, em, pw]() {
        std::string body = nlohmann::json{{"email", em}, {"password", pw}}.dump();
        HttpResponse r = HttpClient::post(h, p, pre + "/auth/login", body, "", tls);
        if (r.status == 200) {
            nlohmann::json j = jParse(r.body);
            std::string tok = jStr(j, "token");
            std::string id  = jStr(j, "id");
            if (tok.empty()) {
                logged_.store(false);
                setMsg("Resposta de login invalida (token ausente)");
                return;
            }
            {
                std::lock_guard<std::mutex> lk(mtx_);
                token_    = tok;
                playerId_ = id;
            }
            logged_.store(true);
            setMsg("Conectado a Cyber Station");

            // Fetch full player profile immediately after login.
            HttpResponse me = HttpClient::get(h, p, pre + "/me", tok, tls);
            if (me.status == 200) {
                applyMePayload(me.body);
            }
        } else {
            logged_.store(false);
            setMsg(r.status == 0 ? "Backend offline (loja premium indisponivel)"
                                 : "Credenciais invalidas (registre-se no servidor)");
        }
    });
}

void StoreClient::fetchStoreAsync() {
    std::string h = host, pre = apiPrefix;
    int p = port;
    bool tls = useTls;
    enqueueTask([this, h, p, tls, pre]() {
        HttpResponse r = HttpClient::get(h, p, pre + "/store", "", tls);
        if (r.status == 200) {
            std::vector<PremiumItem> its;
            std::vector<GemPack>     pks;
            nlohmann::json j = jParse(r.body);
            auto itemsArr = j.find("items");
            if (itemsArr != j.end() && itemsArr->is_array()) {
                for (const auto& o : *itemsArr) {
                    if (!o.is_object()) continue;
                    PremiumItem it;
                    it.id   = jStr(o, "id");
                    it.name = jStr(o, "name");
                    it.type = jStr(o, "type");
                    it.gems = static_cast<int>(jNum(o, "gems"));
                    if (!it.id.empty()) its.push_back(it);
                }
            }
            auto packsArr = j.find("gemPacks");
            if (packsArr != j.end() && packsArr->is_array()) {
                for (const auto& o : *packsArr) {
                    if (!o.is_object()) continue;
                    GemPack gp;
                    gp.id       = jStr(o, "id");
                    gp.gems     = static_cast<int>(jNum(o, "gems"));
                    gp.priceBRL = jNum(o, "priceBRL");
                    if (!gp.id.empty()) pks.push_back(gp);
                }
            }
            {
                std::lock_guard<std::mutex> lk(mtx_);
                items_ = its;
                packs_ = pks;
            }
            setMsg("Catalogo da loja carregado");
        } else {
            setMsg(r.status == 0 ? "Backend offline" : "Falha ao carregar a loja");
        }
    });
}

void StoreClient::refreshAsync() {
    if (!logged_.load()) return;
    std::string h = host, pre = apiPrefix, tok;
    int p = port;
    bool tls = useTls;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        tok = token_;
    }
    if (tok.empty()) return;
    enqueueTask([this, h, p, tls, pre, tok]() {
        HttpResponse r = HttpClient::get(h, p, pre + "/me", tok, tls);
        if (r.status == 200) {
            applyMePayload(r.body);
        }
    });
}

void StoreClient::buyItemAsync(const std::string& itemId) {
    if (!logged_.load()) { setMsg("Faca login na loja primeiro"); return; }
    if (busy_.exchange(true)) return;
    std::string h = host, pre = apiPrefix, tok, id = itemId;
    int p = port;
    bool tls = useTls;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        tok = token_;
    }
    if (tok.empty()) { busy_.store(false); setMsg("Faca login na loja primeiro"); return; }
    enqueueTask([this, h, p, tls, pre, tok, id]() {
        BusyGuard bg(&busy_);
        std::string body = nlohmann::json{{"itemId", id}}.dump();
        HttpResponse r = HttpClient::post(h, p, pre + "/store/buy-item", body, tok, tls);
        if (r.status == 200) {
            applyMePayload(r.body);
            setMsg("Item comprado!");
        } else if (r.status == 402) {
            setMsg("Gems insuficientes");
        } else {
            setMsg(r.status == 0 ? "Backend offline" : "Falha na compra");
        }
    });
}

void StoreClient::buyGemsAsync(const std::string& packId) {
    if (!logged_.load()) { setMsg("Faca login na loja primeiro"); return; }
    if (busy_.exchange(true)) return;
    std::string h = host, pre = apiPrefix, tok, id = packId;
    int p = port;
    bool tls = useTls;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        tok = token_;
    }
    if (tok.empty()) { busy_.store(false); setMsg("Faca login na loja primeiro"); return; }
    enqueueTask([this, h, p, tls, pre, tok, id]() {
        BusyGuard bg(&busy_);
        std::string body = nlohmann::json{{"packId", id}}.dump();
        HttpResponse r = HttpClient::post(h, p, pre + "/store/buy-gems", body, tok, tls);
        if (r.status == 200) {
            std::string url = jStr(jParse(r.body), "url");
            if (!url.empty() && isAllowedCheckoutUrl(url)) {
                if (HttpClient::openBrowser(url)) {
                    setMsg("Abrindo pagamento seguro (Stripe)...");
                } else {
                    setMsg("Falha ao abrir navegador para pagamento");
                }
            } else if (!url.empty()) {
                setMsg("URL de pagamento recusada (dominio invalido)");
            } else {
                setMsg("Configure STRIPE_SECRET_KEY no servidor p/ pagamento real");
            }
        } else {
            setMsg(r.status == 0 ? "Backend offline" : "Falha ao iniciar pagamento");
        }
    });
}

void StoreClient::submitLeaderboardAsync(const std::string& date, int mode, int wave, int kills, int score) {
    if (!logged_.load()) { setMsg("Faca login na loja primeiro"); return; }
    std::string h = host, pre = apiPrefix, tok, d = date;
    int p = port;
    bool tls = useTls;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        tok = token_;
    }
    if (tok.empty()) { setMsg("Faca login na loja primeiro"); return; }
    enqueueTask([this, h, p, tls, pre, tok, d, mode, wave, kills, score]() {
        nlohmann::json payload = {
            {"mode", mode},
            {"wave", wave},
            {"kills", kills},
            {"score", score}
        };
        if (!d.empty()) payload["date"] = d;
        HttpResponse r = HttpClient::post(h, p, pre + "/leaderboard", payload.dump(), tok, tls);
        if (r.status == 200) {
            setMsg("Score enviado ao ranking diario!");
        } else {
            setMsg(r.status == 0 ? "Backend offline" : "Falha ao enviar score");
        }
    });
}

void StoreClient::fetchDailyLeaderboardAsync(const std::string& date, int mode) {
    std::string h = host, pre = apiPrefix, d;
    for (char c : date) {
        if ((c >= '0' && c <= '9') || c == '-') d.push_back(c);
    }
    int p = port;
    bool tls = useTls;
    enqueueTask([this, h, p, tls, pre, d, mode]() {
        std::string path = pre + "/leaderboard/daily?mode=" + std::to_string(mode);
        if (!d.empty()) path += "&date=" + d;
        HttpResponse r = HttpClient::get(h, p, path, "", tls);
        if (r.status == 200) {
            std::vector<OnlineLeaderboardRow> rows;
            nlohmann::json j = jParse(r.body);
            auto arr = j.find("entries");
            if (arr != j.end() && arr->is_array()) {
                for (const auto& o : *arr) {
                    if (!o.is_object()) continue;
                    OnlineLeaderboardRow row;
                    row.name  = jStr(o, "name");
                    row.date  = jStr(o, "date");
                    row.wave  = static_cast<int>(jNum(o, "wave"));
                    row.kills = static_cast<int>(jNum(o, "kills"));
                    row.score = static_cast<int>(jNum(o, "score"));
                    rows.push_back(std::move(row));
                }
            }
            {
                std::lock_guard<std::mutex> lk(mtx_);
                dailyLeaderboard_ = std::move(rows);
            }
            setMsg("Ranking diario carregado");
        } else {
            setMsg(r.status == 0 ? "Backend offline" : "Falha ao carregar ranking");
        }
    });
}
