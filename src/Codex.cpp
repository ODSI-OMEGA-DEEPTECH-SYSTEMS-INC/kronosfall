#include "Codex.h"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#else
#include <unistd.h>
#endif

namespace {

constexpr const char* kCodexHeader = "KRONOSFALL_CODEX_V1";

// Order strictly matches enum class EnemyType (0..51) in src/Enemy.h.
constexpr CodexEntryInfo kEntries[CodexSystem::kEnemyTypeCount] = {
    // 0..8 — Maquinas KRONOS
    {  0, "Batedor",            "KRONOS",            "Dano rapido / Perfurante",   "Unidade leve de patrulha usada para cercar sobreviventes." },
    {  1, "Tanque IRON-VIII",   "KRONOS",            "Perfurante / EMP",           "Blindado pesado de assalto com chassi reforcado." },
    {  2, "Atirador",           "KRONOS",            "Flanqueio / Ricochete",      "Infantaria mecanizada de fogo sustentado a media distancia." },
    {  3, "Chefe IRON-VIII",    "KRONOS",            "EMP / Crio",                 "Unidade de comando de setor equipada com barragens de plasma." },
    {  4, "Morph-X",            "KRONOS",            "Incendiario / Burst",        "Liga liquida adaptativa que regenera e se divide sob dano." },
    {  5, "Drone Cacador",      "KRONOS",            "Alcance longo / EMP",        "Drone aereo autonomo que orbita o alvo disparando rajadas." },
    {  6, "Sentinela KRONOS",   "KRONOS",            "Cobertura / Perfurante",     "Torreta fixa de defesa de perimetro com cadencia elevada." },
    {  7, "Kamikaze",           "KRONOS",            "Abate a distancia",          "Drone carregado com celula instavel que detona no contato." },
    {  8, "Franco-Atirador",    "KRONOS",            "Aproximacao rapida",         "Unidade de precisao que recua ao detectar ameaca proxima." },

    // 9..12 — Alienigenas
    {  9, "Zergling",           "Alienigena",        "Dano em area / Ricochete",   "Predador agil que ataca em enxames coordenados." },
    { 10, "Hidra",              "Alienigena",        "Esquiva lateral / Crio",     "Bio-artilharia que cospe projeteis acidos corrosivos." },
    { 11, "Matriarca",          "Alienigena",        "Incendiario / Area",         "Tanque organico que libera crias ao ser abatido." },
    { 12, "Chefe Alienigena",   "Alienigena",        "Perfurante / Mobilidade",    "Organismo alfa com multiplos padroes de ataque." },

    // 13..16 — KRONOS-WarCraft & Omega
    { 13, "Orc Cibernetico",    "KRONOS-WarCraft",   "Crio / Desaceleracao",       "Guerreiro aumentado por implantes que avanca em investida." },
    { 14, "Paladino Corrompido","KRONOS-WarCraft",   "Perfurante / Burst",         "Defensor antigo infectado por nanobots dourados e sombrios." },
    { 15, "Executor Morto-Vivo","KRONOS-WarCraft",   "Incendiario / Controle",     "Endoesqueleto necrotico capaz de se reerguer uma vez." },
    { 16, "Chefe Omega",        "Hibrido",           "DPS alto / Esquiva",         "Aberracao biomecanica extrema surgida apos longas cacadas." },

    // 17..25 — Sobrenaturais
    { 17, "Espectro",           "Sobrenatural",      "Rajadas rapidas",            "Entidade semi-invisivel que atravessa barreiras fisicas." },
    { 18, "Espectro de Elite",  "Sobrenatural",      "Alcance longo / Crio",       "Manifestacao superior capaz de pulsos psionicos em area." },
    { 19, "Zumbi",              "Sobrenatural",      "Incendiario / Kiting",       "Corpo reanimado resistente que espalha infeccao." },
    { 20, "Zumbi Furioso",      "Sobrenatural",      "Crio / Distancia",           "Infectado que entra em frenesi ao se aproximar do alvo." },
    { 21, "Zumbi da Horda",     "Sobrenatural",      "Dano em area / Ricochete",   "Servo fraco invocado em massa pelo Senhor Zumbi." },
    { 22, "Chefe Poltergeist",  "Sobrenatural",      "Perfurante / Reacao rapida", "Espirito instavel que teleporta, oculta-se e invoca elites." },
    { 23, "Senhor Zumbi",       "Sobrenatural",      "Incendiario / Foco",         "Soberano putrefato de tres fases com regeneracao e invocacoes." },
    { 24, "Espectro Sombrio",   "Sobrenatural",      "Crio / Atordoamento",        "Predador veloz feito de sombra que drena vitalidade." },
    { 25, "Banshee Uivadora",   "Sobrenatural",      "Abate prioritario",          "Grito sonico que retarda os movimentos do jogador." },

    // 26..30 — Meca-Organica
    { 26, "Drone Corruptor",    "Meca-Organica",     "EMP / Alcance",              "Vetor biomecanico que degrada estruturas defensivas." },
    { 27, "Mech Ceifador",      "Meca-Organica",     "Crio / Distancia",           "Unidade rapida armada com laminas duplas de energia." },
    { 28, "Colosso do Vazio",   "Meca-Organica",     "Perfurante / DPS continuo",  "Titã biomecanico colossal com blindagem massiva." },
    { 29, "Rastejador de Cerco","Meca-Organica",     "Flanqueio rapido",           "Plataforma movel que ancora para disparar artilharia em area." },
    { 30, "Parasita Neural",    "Meca-Organica",     "Foco imediato",              "Organismo psionico que controla inimigos menores proximos." },

    // 31..35 — Faccao das Trevas
    { 31, "Cavaleiro Lich",     "Trevas",            "Incendiario / Esquiva",      "Conjurador gelido capaz de imobilizar alvos temporariamente." },
    { 32, "Berserker de Sangue","Trevas",            "Finalizacao rapida",         "Combatente que amplifica o proprio dano conforme perde vida." },
    { 33, "Cacador de Demonios","Trevas",            "Crio / Area",                "Duelista agil especializado em esquivas e golpes duplos." },
    { 34, "Ceifador de Almas",  "Trevas",            "Distancia / Burst",          "Espectro letal que converte dano causado em cura propria." },
    { 35, "Wyrm de Gelo",       "Trevas",            "Incendiario / Mobilidade",   "Dragao alado que cobre o terreno com tempestades gelidas." },

    // 36..40 — Faccao Infernal
    { 36, "Golem de Magma",     "Infernal",          "Crio",                       "Colosso de rocha fundida imune a fogo e fragil ao gelo." },
    { 37, "Cuspidor Acido",     "Infernal",          "Mobilidade / Alcance",       "Criatura que cria pocas corrosivas persistentes no chao." },
    { 38, "Arauto Infernal",    "Infernal",          "Crio / Esquiva",             "Emissario do fogo que faz irromper geiseres de lava." },
    { 39, "Morcego Carmesim",   "Infernal",          "Ricochete / Area",           "Enxame alado fragil que pressiona em grande numero." },
    { 40, "Tita Vulcanico",     "Infernal",          "Crio / Perfurante",          "Mega-chefe da zona infernal com reserva colossal de energia." },

    // 41..45 — Humanoides Corrompidos
    { 41, "Samurai Cibernetico","Corrompidos",       "Crio / Contra-ataque",       "Espadachim aumentado que executa combos rapidos de tres golpes." },
    { 42, "Medico da Praga",    "Corrompidos",       "Alcance / Mobilidade",       "Alquimista urbano que arremessa bombas de veneno." },
    { 43, "Necromante",         "Corrompidos",       "Foco prioritario",           "Operador sombrio que ressuscita aliados abatidos." },
    { 44, "Guarda de Ferro",    "Corrompidos",       "Perfurante / EMP",           "Infantaria de elite lenta com armadura extremamente alta." },
    { 45, "Atirador Fantasma",  "Corrompidos",       "Rastreio apos disparo",      "Sniper camuflado que se revela apenas ao atirar." },

    // 46..51 — Criaturas Abissais
    { 46, "Enguia Abissal",     "Abissal",           "Movimento continuo",         "Predador subterraneo que emerge diretamente sob o alvo." },
    { 47, "Perseguidor do Vazio","Abissal",          "Giro rapido / Area",         "Cacador dimensional que teleporta para as costas do jogador." },
    { 48, "Materia Escura",     "Abissal",           "Dano em area / Crio",        "Anomalia instavel que se fragmenta em tres ao morrer." },
    { 49, "Cria do Caos",       "Abissal",           "Adaptacao / Burst",          "Entidade imprevisivel que alterna entre melee, tiro e magia." },
    { 50, "Leviata",            "Abissal",           "Perfurante / Esquiva",       "Soberano abissal multi-fase encontrado no Novo Jogo+." },
    { 51, "Arconte",            "Abissal",           "Dominio total / Burst",      "Chefe secreto da Dimensao Zero no NG++, mestre de tres fases." }
};

static_assert(sizeof(kEntries) / sizeof(kEntries[0]) == CodexSystem::kEnemyTypeCount,
              "kEntries must match kEnemyTypeCount");

bool atomicWriteText(const std::string& path, const std::string& content) {
    std::error_code ec;
    const std::filesystem::path target(path);
    if (target.has_parent_path()) {
        std::filesystem::create_directories(target.parent_path(), ec);
    }

    const std::string tmpPath = path + ".tmp";
    FILE* f = std::fopen(tmpPath.c_str(), "wb");
    if (!f) return false;

    const size_t written = std::fwrite(content.data(), 1, content.size(), f);
    bool ok = (written == content.size()) && (std::fflush(f) == 0);
#ifdef _WIN32
    if (ok) _commit(_fileno(f));
#else
    if (ok) fsync(fileno(f));
#endif
    if (std::fclose(f) != 0) ok = false;
    if (!ok) {
        std::remove(tmpPath.c_str());
        return false;
    }

#ifdef _WIN32
    if (MoveFileExA(tmpPath.c_str(), path.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        return true;
    }
    std::remove(tmpPath.c_str());
    return false;
#else
    if (std::rename(tmpPath.c_str(), path.c_str()) == 0) return true;
    std::remove(tmpPath.c_str());
    return false;
#endif
}

std::string stripCR(std::string s) {
    s.erase(std::remove(s.begin(), s.end(), '\r'), s.end());
    return s;
}

} // namespace

CodexSystem::CodexSystem() {
    reset();
}

void CodexSystem::reset() {
    encounters_.fill(0);
    kills_.fill(0);
}

void CodexSystem::recordEncounter(int typeId) {
    if (!isValidType(typeId)) return;
    ++encounters_[static_cast<size_t>(typeId)];
}

void CodexSystem::recordKill(int typeId) {
    if (!isValidType(typeId)) return;
    const size_t idx = static_cast<size_t>(typeId);
    ++kills_[idx];
    if (encounters_[idx] == 0) {
        encounters_[idx] = 1;
    }
}

bool CodexSystem::isDiscovered(int typeId) const {
    if (!isValidType(typeId)) return false;
    const size_t idx = static_cast<size_t>(typeId);
    return encounters_[idx] > 0 || kills_[idx] > 0;
}

int CodexSystem::killsFor(int typeId) const {
    if (!isValidType(typeId)) return 0;
    return kills_[static_cast<size_t>(typeId)];
}

int CodexSystem::encountersFor(int typeId) const {
    if (!isValidType(typeId)) return 0;
    return encounters_[static_cast<size_t>(typeId)];
}

int CodexSystem::discoveredCount() const {
    int count = 0;
    for (int i = 0; i < kEnemyTypeCount; ++i) {
        if (encounters_[static_cast<size_t>(i)] > 0 || kills_[static_cast<size_t>(i)] > 0) {
            ++count;
        }
    }
    return count;
}

int CodexSystem::totalKills() const {
    int sum = 0;
    for (int k : kills_) {
        sum += k;
    }
    return sum;
}

CodexEntryInfo CodexSystem::entryInfo(int typeId) {
    if (!isValidType(typeId)) {
        return { typeId, "Desconhecido", "Desconhecida", "Nenhuma", "Sem registro no arquivo." };
    }
    return kEntries[static_cast<size_t>(typeId)];
}

bool CodexSystem::save(const std::string& path) const {
    if (path.empty()) return false;
    std::ostringstream out;
    out << kCodexHeader << "\n";
    for (int i = 0; i < kEnemyTypeCount; ++i) {
        const size_t idx = static_cast<size_t>(i);
        if (encounters_[idx] > 0 || kills_[idx] > 0) {
            out << "entry " << i << " " << encounters_[idx] << " " << kills_[idx] << "\n";
        }
    }
    return atomicWriteText(path, out.str());
}

bool CodexSystem::load(const std::string& path) {
    if (path.empty()) return false;
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return false;

    std::string header;
    if (!std::getline(in, header)) return false;
    header = stripCR(header);
    if (header != kCodexHeader) return false;

    std::array<int, kEnemyTypeCount> nextEnc{};
    std::array<int, kEnemyTypeCount> nextKills{};

    std::string line;
    while (std::getline(in, line)) {
        line = stripCR(line);
        if (line.empty() || line[0] == '#') continue;
        std::istringstream iss(line);
        std::string tag;
        int typeId = -1;
        int enc = 0;
        int kl = 0;
        if (!(iss >> tag >> typeId >> enc >> kl)) continue;
        if (tag != "entry" || !isValidType(typeId)) continue;
        if (enc < 0) enc = 0;
        if (kl < 0) kl = 0;
        if (kl > 0 && enc == 0) enc = 1;
        const size_t idx = static_cast<size_t>(typeId);
        nextEnc[idx] = enc;
        nextKills[idx] = kl;
    }

    encounters_ = nextEnc;
    kills_ = nextKills;
    return true;
}
