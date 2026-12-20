#pragma once
// ─────────────────────────────────────────────────────────────────────────────
// NetClient — multiplayer em tempo real via WebSocket (RFC 6455) sobre Winsock.
//
// Conecta ao backend Node.js (server/game-server) em ws://127.0.0.1:9000/ws
// (ou via gateway nginx em ws://127.0.0.1:8080/ws). Toda a I/O de rede roda numa
// THREAD em segundo plano para nao travar a thread de render da raylib:
//   - O jogo chama sendState(...) -> enfileira um JSON {"t":"state",...}.
//   - A thread de fundo conecta, faz o handshake, envia a fila e recebe frames.
//   - Mensagens {"t":"peer",...} atualizam a lista de peers (protegida por mutex).
//   - poll(dt) (main thread) envelhece/expira peers e publica um snapshot.
// Robusto: se a conexao cair, a thread tenta reconectar com backoff; o jogo
// continua jogavel offline (enabled permanece true mas peers fica vazio).
// ─────────────────────────────────────────────────────────────────────────────
#include <cstdint>
#include <vector>
#include <string>
#include <thread>
#include <mutex>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <chrono>

struct NetPeer {
    std::string id;
    float       x         = 0.0f;
    float       y         = 0.0f;
    int         charClass = 0;   // 0..5
    int         facing    = 1;   // -1/1
    bool        moving    = false;
    bool        downed    = false;
    char        name[24]  = {0};
    float       lastSeen  = 0.0f; // segundos desde o último pacote recebido
};

struct NetEnemyHp {
    uint32_t id = 0;
    float    hp = 0.0f;
    float    x  = 0.0f;
    float    y  = 0.0f;
};

struct NetWorldEventSync {
    int   type     = 0;
    float x        = 0.0f;
    float y        = 0.0f;
    float progress = 0.0f;
    bool  done     = false;
};

struct NetReviveEvent {
    std::string from;
    std::string target;
};

struct NetAllyProjectile {
    std::string from;
    float       x   = 0.0f;
    float       y   = 0.0f;
    float       vx  = 0.0f;
    float       vy  = 0.0f;
    uint32_t    col = 0x00EBFF;
};

class NetClient {
public:
    std::atomic<bool> enabled{false};

    // Inicia a thread de rede apontando para wsUrl (default ws://127.0.0.1:9000/ws).
    // authToken: JWT enviado no header Authorization do handshake (o servidor
    // recusa o upgrade com 401 sem token válido). opcional só p/ testes off.
    // Retorna true se a thread subiu (a conexao em si ocorre em segundo plano).
    bool init(const char* myName, uint32_t myId, const char* wsUrl = nullptr,
              const char* authToken = nullptr);
    bool init(const char* myName, const std::string& myId, const char* wsUrl = nullptr,
              const char* authToken = nullptr);
    void shutdown();

    // Enfileira o estado local. Throttle interno (~10x/s); pode chamar todo frame.
    void sendState(float x, float y, int charClass, int facing, bool moving, bool downed = false);

    // Main thread: envelhece e expira peers, publica o snapshot lido por peers().
    void poll(float dt);

    // Grupo/aliança: entra numa sala (party). "lobby" = sala publica.
    void joinParty(const std::string& room);
    std::string currentRoom() const;

    // ── Chat de sala ───────────────────────────────────────────────────────────
    void sendChat(const std::string& text);          // envia {"t":"chat",...}
    // Drena as mensagens de chat recebidas desde a última chamada (id != o meu).
    std::vector<std::pair<std::string,std::string>> drainChats();

    // ── Sincronização de inimigos ──────────────────────────────────────────────
    void sendEnemyDeath(uint32_t enemyId);           // envia {"t":"edeath","id":...}
    // Drena os IDs de inimigos abatidos por outros jogadores (evita "fantasmas").
    std::vector<uint32_t> drainEnemyDeaths();

    // ── Co-op sync queues (HP / world events / revive) ─────────────────────────
    void sendEnemyHp(uint32_t enemyId, float hp, float x, float y);
    std::vector<NetEnemyHp> drainEnemyHps();
    void sendWorldEvent(int eventType, float x, float y, float progress, bool done);
    std::vector<NetWorldEventSync> drainWorldEvents();
    void sendRevive(const std::string& targetId);
    std::vector<NetReviveEvent> drainRevives();
    void sendAllyProjectile(float x, float y, float vx, float vy, uint32_t col);
    std::vector<NetAllyProjectile> drainAllyProjectiles();

    // Jogadores remotos vistos nos últimos ~3s (snapshot, só lido na main thread).
    const std::vector<NetPeer>& peers() const { return snapshot_; }

    bool connected() const { return connected_.load(); }

    ~NetClient();

private:
    // ── Estado compartilhado entre main thread e thread de rede ───────────────
    std::thread              thread_;
    std::mutex               mtx_;
    std::condition_variable  cv_;
    std::atomic<bool>        running_{false};
    std::atomic<bool>        connected_{false};

    std::vector<NetPeer>     peersShared_;   // atualizado pela thread de rede
    std::vector<NetPeer>     snapshot_;       // só main thread (retornado por peers())
    std::deque<std::string>  outQueue_;       // JSONs a enviar (preenchido na main)
    std::deque<std::pair<std::string,std::string>> chatIn_;  // chats recebidos
    std::deque<uint32_t>          enemyDeathIn_;   // mortes de inimigos recebidas
    std::deque<NetEnemyHp>        enemyHpIn_;      // HP sync updates
    std::deque<NetWorldEventSync> worldEventIn_;   // world event sync updates
    std::deque<NetReviveEvent>    reviveIn_;       // co-op revive signals
    std::deque<NetAllyProjectile> allyProjIn_;     // co-op ally projectiles

    std::string myId_;
    char        myName_[24] = {0};
    // Throttle do sendState (era um static de funcao — compartilhado entre
    // instancias e sem reset no shutdown/init).
    std::chrono::steady_clock::time_point lastSend_ = std::chrono::steady_clock::now();

    // URL alvo
    std::string host_ = "127.0.0.1";
    int         port_ = 9000;
    std::string path_ = "/ws";
    std::string room_ = "lobby";   // sala/party atual (protegida por mtx_)
    std::string token_;            // JWT p/ header Authorization no handshake

    // ── Implementação da thread (NetClient.cpp) ───────────────────────────────
    void netThreadMain();
};
