#include "SaveManager.h"
#include "UiFont.h"
#include "CraftingSystem.h"
#include "UiFont.h"
#include "SkillTree.h"
#include "UiFont.h"
#include "../integration/steam/SteamIntegration.h"
#include "UiFont.h"
#include <cstdio>
#include <cstring>
#include <ctime>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <algorithm>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#include <io.h>
#undef DrawText
#undef DrawTextEx
#else
#include <unistd.h>
#endif
#include <raylib.h>

// ─── Helpers ─────────────────────────────────────────────────────────────────

static bool isValidSlot(int slot) { return slot >= 0 && slot < SAVE_SLOTS; }

static uint32_t checksumPayload(const std::string& s) {
    uint32_t h = 0x811c9dc5u;
    for (unsigned char c : s) {
        h ^= c;
        h *= 0x01000193u;
    }
    return h;
}

static int parseVersionHeader(const std::string& header) {
    int v = 0;
    if (std::sscanf(header.c_str(), "DARKNET_SAVE_V%d", &v) == 1) return v;
    return 0;
}

static ZoneID clampZone(int v) {
    const int max = static_cast<int>(ZoneID::InfernoZone); // 10 (KronosNexus is 3!)
    if (v < 0) return ZoneID::LARuins;
    if (v > max) return ZoneID::InfernoZone;
    return static_cast<ZoneID>(v);
}

static EvolutionPath clampEvolutionPath(int v) {
    const int max = static_cast<int>(EvolutionPath::ExecutorOmega);
    if (v < 0) return EvolutionPath::None;
    if (v > max) return EvolutionPath::ExecutorOmega;
    return static_cast<EvolutionPath>(v);
}

static CharacterClass clampCharacterClass(int v) {
    const int max = static_cast<int>(CharacterClass::COUNT) - 1;
    if (v < 0) return CharacterClass::Soldado;
    if (v > max) return static_cast<CharacterClass>(max);
    return static_cast<CharacterClass>(v);
}

static std::string stripCR(std::string s) {
    s.erase(std::remove(s.begin(), s.end(), '\r'), s.end());
    return s;
}

static std::string escapeToken(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '\r' || c == '\n') out.push_back(' ');
        else if (c == '|') out.push_back('/');
        else out.push_back(c);
    }
    return out;
}

static std::vector<std::string> splitPipe(const std::string& s) {
    std::vector<std::string> parts;
    size_t start = 0;
    while (true) {
        size_t p = s.find('|', start);
        if (p == std::string::npos) {
            parts.push_back(s.substr(start));
            break;
        }
        parts.push_back(s.substr(start, p - start));
        start = p + 1;
    }
    return parts;
}

static std::string resolveSavesDir() {
    std::error_code ec;
    // Prefer portable CWD ./saves (tests, CI, portable zip). Fall back to user data dir
    // when installed in a read-only location such as Program Files.
    if (std::filesystem::create_directories("saves", ec) || std::filesystem::is_directory("saves", ec)) {
        std::ofstream probe("saves/.write_probe", std::ios::out | std::ios::trunc);
        if (probe.is_open()) {
            probe.close();
            std::filesystem::remove("saves/.write_probe", ec);
            return "saves";
        }
    }
#ifdef _WIN32
    if (const char* appdata = std::getenv("APPDATA"); appdata && appdata[0] != '\0') {
        std::string dir = std::string(appdata) + "\\Kronosfall\\saves";
        std::filesystem::create_directories(dir, ec);
        if (!ec) return dir;
    }
#else
    if (const char* home = std::getenv("HOME"); home && home[0] != '\0') {
        std::string dir = std::string(home) + "/.local/share/kronosfall/saves";
        std::filesystem::create_directories(dir, ec);
        if (!ec) return dir;
    }
#endif
    return "saves";
}

void SaveManager::ensureSavesDir() {
    std::error_code ec;
    std::filesystem::create_directories(resolveSavesDir(), ec);
}

std::string SaveManager::slotPath(int slot) {
    std::string base = resolveSavesDir();
    if (!isValidSlot(slot)) return base + "/darknet_slot_INVALID.txt";
    return base + "/darknet_slot" + std::to_string(slot) + ".txt";
}

// ─── Equipment resolution ─────────────────────────────────────────────────────

static Equipment resolveEquipByName(const char* name) {
    if (!name || strcmp(name, "none") == 0 || name[0] == '\0') return {};
    if (strcmp(name, "Pistola Plasma") == 0)     return EDB::pistolaPlas();
    if (strcmp(name, "Rifle de Energia") == 0)   return EDB::rifleEnergia();
    if (strcmp(name, "Canhao EMP") == 0)         return EDB::canhaoEMP();
    if (strcmp(name, "Colete Militar") == 0)     return EDB::coleteMilitar();
    if (strcmp(name, "Armadura Avancada") == 0)  return EDB::armaduraAvan();
    if (strcmp(name, "Exoesqueleto Titan") == 0) return EDB::exoesqueleto();
    if (strcmp(name, "Chip de Velocidade") == 0) return EDB::chipVel();
    if (strcmp(name, "Neural Link") == 0)        return EDB::neuralLink();
    if (strcmp(name, "Quantum Core") == 0)       return EDB::quantumCore();
    return CraftingSystem::findCraftedEquipByName(name);
}

static Equipment resolveEquipById(const char* id) {
    if (!id || strcmp(id, "none") == 0 || id[0] == '\0') return {};
    Equipment eq = EDB::byId(id);
    if (!eq.isEmpty()) return eq;
    eq = CraftingSystem::findCraftedEquipById(id);
    if (!eq.isEmpty()) return eq;
    return resolveEquipByName(id);
}

static std::string equipSaveToken(const Equipment& eq) {
    if (eq.isEmpty()) return "none";
    return eq.id.empty() ? eq.name : eq.id;
}

static void writeEquipFull(std::ostringstream& out, const char* key, const Equipment& eq) {
    if (eq.isEmpty()) return;
    out << key << " "
        << escapeToken(equipSaveToken(eq)) << "|"
        << escapeToken(eq.name) << "|"
        << escapeToken(eq.description) << "|"
        << static_cast<int>(eq.slot) << "|"
        << eq.primary << "|"
        << eq.secondary << "|"
        << static_cast<int>(eq.color.r) << ","
        << static_cast<int>(eq.color.g) << ","
        << static_cast<int>(eq.color.b) << ","
        << static_cast<int>(eq.color.a) << "|"
        << eq.tier << "|"
        << eq.upgradeLevel << "|"
        << eq.bonusDamage << "|"
        << eq.bonusHealth << "|"
        << eq.bonusSpeed << "|"
        << eq.bonusDefense << "|"
        << eq.bonusCrit << "|"
        << eq.bonusVampirism << "|"
        << escapeToken(eq.affixPrefix) << "|"
        << escapeToken(eq.affixSuffix) << "|"
        << escapeToken(eq.baseName) << "|"
        << eq.affixCount << "\n";
}

static Equipment parseEquipFull(const std::string& raw) {
    auto p = splitPipe(raw);
    if (p.size() < 6) return {};
    Equipment eq = resolveEquipById(p[0].c_str());
    if (eq.id.empty() && p[0] != "none") eq.id = p[0];
    try {
        if (!p[1].empty()) eq.name = p[1];
        if (!p[2].empty()) eq.description = p[2];
        int slotInt = std::stoi(p[3]);
        if (slotInt < 0 || slotInt > static_cast<int>(EquipSlot::Implant)) return {};
        eq.slot = static_cast<EquipSlot>(slotInt);
        eq.primary = std::stof(p[4]);
        eq.secondary = std::stof(p[5]);
        if (p.size() >= 7) {
            int r = 255, g = 255, b = 255, a = 255;
            if (std::sscanf(p[6].c_str(), "%d,%d,%d,%d", &r, &g, &b, &a) == 4) {
                eq.color = { (unsigned char)std::clamp(r, 0, 255),
                             (unsigned char)std::clamp(g, 0, 255),
                             (unsigned char)std::clamp(b, 0, 255),
                             (unsigned char)std::clamp(a, 0, 255) };
            }
        }
        if (p.size() >= 8)  eq.tier = std::clamp(std::stoi(p[7]), 1, 5);
        if (p.size() >= 9)  eq.upgradeLevel = std::clamp(std::stoi(p[8]), 0, 3);
        if (p.size() >= 10) eq.bonusDamage = std::stof(p[9]);
        if (p.size() >= 11) eq.bonusHealth = std::stof(p[10]);
        if (p.size() >= 12) eq.bonusSpeed = std::stof(p[11]);
        if (p.size() >= 13) eq.bonusDefense = std::stof(p[12]);
        if (p.size() >= 14) eq.bonusCrit = std::stof(p[13]);
        if (p.size() >= 15) eq.bonusVampirism = std::stof(p[14]);
        if (p.size() >= 16) eq.affixPrefix = p[15];
        if (p.size() >= 17) eq.affixSuffix = p[16];
        if (p.size() >= 18) eq.baseName = p[17];
        if (p.size() >= 19) eq.affixCount = std::clamp(std::stoi(p[18]), 0, 10);
    } catch (...) {
        return {};
    }
    return eq;
}

static bool atomicWriteBinary(const std::string& path, const std::string& content) {
    std::string tmpPath = path + ".tmp";
    FILE* f = std::fopen(tmpPath.c_str(), "wb");
    if (!f) return false;
    size_t written = std::fwrite(content.data(), 1, content.size(), f);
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

// ─── Save ────────────────────────────────────────────────────────────────────

void SaveManager::save(const Player& player, const std::vector<Quest>& quests, ZoneID zone,
                       int slot, float playMinutes, int totalKills,
                       int totalDeaths, int bossesKilled, int portalsSealed,
                       int difficultyLevel, int gameTotalKills,
                       const std::vector<std::string>* buildingLines, int ngPlus,
                       const SaveGameMeta* meta) {
    if (!isValidSlot(slot)) return;
    ensureSavesDir();
    std::string path = slotPath(slot);

    std::ostringstream out;
    out << "slot " << slot << "\n";

    time_t now = time(nullptr);
    struct tm* tm_info = localtime(&now);
    char dateBuf[32] = {};
    if (tm_info) strftime(dateBuf, sizeof(dateBuf), "%Y-%m-%d %H:%M:%S", tm_info);
    out << "saveDate " << dateBuf << "\n";

    // Player core
    out << "posX "         << player.position.x   << "\n";
    out << "posY "         << player.position.y   << "\n";
    out << "health "       << player.health       << "\n";
    out << "maxHealth "    << player.maxHealth    << "\n";
    out << "attackDamage " << player.attackDamage << "\n";
    out << "attackRange "  << player.attackRange  << "\n";
    out << "speed "        << player.speed        << "\n";
    out << "defense "      << player.defense      << "\n";
    out << "charClass "        << (int)player.getCharClass()   << "\n";
    out << "baseMaxHealth "    << player.getBaseMaxHealth()    << "\n";
    out << "baseAttackDamage " << player.getBaseAttackDamage() << "\n";
    out << "baseSpeed "        << player.getBaseSpeed()        << "\n";
    out << "baseAttackRange "  << player.getBaseAttackRange()  << "\n";
    out << "baseDefense "      << player.getBaseDefense()      << "\n";
    out << "level "        << player.level         << "\n";
    out << "xp "           << player.xp            << "\n";
    out << "xpToNext "     << player.xpToNextLevel << "\n";
    out << "credits "      << player.credits       << "\n";
    out << "zone "         << static_cast<int>(zone) << "\n";

    // Evolution & cooldown multipliers
    out << "evolutionPath " << static_cast<int>(player.evolutionPath) << "\n";
    out << "evolutionTier " << player.evolutionTier << "\n";
    out << "cdEvoMult "     << (meta ? meta->cdEvoMult : player.cdEvoMult) << "\n";
    out << "cdFusionMult "  << (meta ? meta->cdFusionMult : player.cdFusionMult) << "\n";

    // Hack Tree (skill tree)
    out << "skillPoints " << player.skillPoints << "\n";
    out << "perkMask "    << player.perkMask    << "\n";

    // Stats & metadata
    out << "totalKills "      << (totalKills > 0 ? totalKills : player.totalKills) << "\n";
    out << "gameTotalKills "  << gameTotalKills  << "\n";
    out << "totalDeaths "     << totalDeaths     << "\n";
    out << "bossesKilled "    << bossesKilled    << "\n";
    out << "portalsSealed "   << portalsSealed   << "\n";
    out << "difficultyLevel " << difficultyLevel << "\n";
    out << "playMinutes "     << playMinutes     << "\n";
    out << "ngPlus "          << ngPlus          << "\n";

    if (meta) {
        out << "pendingLevelUps "    << meta->pendingLevelUps << "\n";
        out << "pendingEvolutions "  << meta->pendingEvolutions << "\n";
        out << "owPhase "            << meta->owPhase << "\n";
        out << "owPhaseKills "       << meta->owPhaseKills << "\n";
        out << "owKillsAtStart "     << meta->owKillsAtStart << "\n";
        out << "owBossDown "         << (meta->owBossDown ? 1 : 0) << "\n";
        out << "storyChapter "       << meta->storyChapter << "\n";
        out << "finalBossSpawned "   << (meta->finalBossSpawned ? 1 : 0) << "\n";
        out << "bossPowersAbsorbed " << meta->bossPowersAbsorbed << "\n";
        out << "omegaKillThreshold " << meta->omegaKillThreshold << "\n";
        out << "materialMetal "      << meta->materialMetal << "\n";
        out << "materialCarapace "   << meta->materialCarapace << "\n";
        out << "playerResources "
            << meta->playerResources[0] << " " << meta->playerResources[1] << " "
            << meta->playerResources[2] << " " << meta->playerResources[3] << " "
            << meta->playerResources[4] << "\n";
        out << "totalCreditsEarned " << meta->totalCreditsEarned << "\n";
        out << "cosmeticColor "      << (meta->hasCosmeticColor ? 1 : 0) << " "
            << (int)meta->playerColor.r << " " << (int)meta->playerColor.g << " "
            << (int)meta->playerColor.b << " " << (int)meta->playerColor.a << "\n";
        out << "ownedCosmeticsCount " << meta->ownedCosmetics.size() << "\n";
        for (const auto& cid : meta->ownedCosmetics)
            out << "ownedCosm " << escapeToken(cid) << "\n";
        out << "tutorialState "
            << (meta->tutorialRewardGiven ? 1 : 0) << " "
            << (meta->tutorialSkipped ? 1 : 0) << " "
            << (meta->tutorialActive ? 1 : 0) << " "
            << meta->tutorialStep << "\n";
        out << "achUnlockedCount " << meta->unlockedAchievements.size() << "\n";
        for (const auto& aid : meta->unlockedAchievements)
            out << "achUnlocked " << escapeToken(aid) << "\n";
        out << "zonesVisitedSet " << meta->zonesVisitedSet << "\n";
        out << "threatLevel "     << meta->threatLevel << "\n";
        out << "worldSeed "       << meta->worldSeed << "\n";
    }

    // Full V8 equipment serialization (preserves crafted IDs, spaces, affixes, upgrades)
    writeEquipFull(out, "weaponV8",  player.equippedWeapon);
    writeEquipFull(out, "armorV8",   player.equippedArmor);
    writeEquipFull(out, "implantV8", player.equippedImplant);

    out << "equipBagV8Count " << player.equipBag.size() << "\n";
    for (const auto& eq : player.equipBag)
        writeEquipFull(out, "equipBagV8", eq);

    // Quests
    out << "questCount " << quests.size() << "\n";
    for (const auto& q : quests)
        out << "quest " << q.id << " " << q.current << " "
            << (q.completed ? 1 : 0) << " " << (q.rewardGiven ? 1 : 0) << "\n";

    // Inventory (V8 uses exact item reconstruction on load)
    out << "inventoryV2 " << player.inventory.size() << "\n";
    for (const auto& item : player.inventory) {
        out << "invItm " << (int)item.type << " " << (int)item.rarity << " " << item.value << " "
            << item.bonusDamage << " " << item.bonusHealth << " " << item.bonusSpeed << " "
            << item.bonusDefense << " " << item.bonusCrit << " " << item.bonusVampirism << "\n";
        out << "invPrefix "   << escapeToken(item.affixPrefix) << "\n";
        out << "invSuffix "   << escapeToken(item.affixSuffix) << "\n";
        out << "invBaseName " << escapeToken(item.baseName)    << "\n";
    }

    if (buildingLines) {
        out << "buildingLineCount " << buildingLines->size() << "\n";
        for (const auto& line : *buildingLines)
            out << "bdg " << line << "\n";
    }

    std::string payload = out.str();
    uint32_t chk = checksumPayload(payload);

    std::ostringstream fileBuf;
    fileBuf << "DARKNET_SAVE_V" << SAVE_VERSION << "\n";
    char chkBuf[16] = {};
    snprintf(chkBuf, sizeof(chkBuf), "%08x", chk);
    fileBuf << "checksum " << chkBuf << "\n";
    fileBuf << payload;

    std::string finalData = fileBuf.str();
    if (atomicWriteBinary(path, finalData)) {
        SteamIntegration::cloudWrite("kronosfall_slot" + std::to_string(slot) + ".sav", finalData);
    }
}

// ─── Load ────────────────────────────────────────────────────────────────────

bool SaveManager::load(Player& player, std::vector<Quest>& quests, ZoneID& zone, int slot,
                       int* gameTotalKillsOut,
                       std::vector<std::string>* buildingLinesOut,
                       int* ngPlusOut,
                       SaveGameMeta* metaOut) {
    if (!isValidSlot(slot)) return false;
    std::string path = slotPath(slot);
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f && slot == 0) f = std::fopen(saveFile, "rb");
    std::string raw;
    if (!f) {
        std::string cloudData;
        if (SteamIntegration::cloudRead("kronosfall_slot" + std::to_string(slot) + ".sav", cloudData)
            && !cloudData.empty()) {
            ensureSavesDir();
            atomicWriteBinary(path, cloudData);
            raw = std::move(cloudData);
        } else {
            return false;
        }
    } else {
        char chunk[4096];
        size_t nread;
        while ((nread = std::fread(chunk, 1, sizeof(chunk), f)) > 0)
            raw.append(chunk, nread);
        std::fclose(f);
    }

    // Normalize CRLF -> LF so checksum matches across Windows/Linux saves.
    raw = stripCR(raw);
    if (raw.empty()) return false;

    size_t nl1 = raw.find('\n');
    std::string header = (nl1 == std::string::npos) ? raw : raw.substr(0, nl1);
    int version = parseVersionHeader(header);
    if (version == 0 || version > SAVE_VERSION || version < 4) return false;

    size_t payloadStart = (nl1 == std::string::npos) ? raw.size() : nl1 + 1;
    bool hasChecksum = false;
    uint32_t expectedChecksum = 0;

    if (payloadStart < raw.size()) {
        size_t nl2 = raw.find('\n', payloadStart);
        std::string secondLine = (nl2 == std::string::npos)
            ? raw.substr(payloadStart)
            : raw.substr(payloadStart, nl2 - payloadStart);
        if (secondLine.rfind("checksum ", 0) == 0) {
            expectedChecksum = static_cast<uint32_t>(
                std::strtoul(secondLine.c_str() + 9, nullptr, 16));
            hasChecksum = true;
            payloadStart = (nl2 == std::string::npos) ? raw.size() : nl2 + 1;
        }
    }

    std::string payload = raw.substr(payloadStart);
    // Validate checksum BEFORE mutating any live game state.
    if (hasChecksum && checksumPayload(payload) != expectedChecksum) {
        return false;
    }

    // Parse into temporary objects; commit only on full success.
    Player tmpPlayer = player;
    tmpPlayer.equipBag.clear();
    tmpPlayer.inventory.clear();
    tmpPlayer.equippedWeapon = Equipment{};
    tmpPlayer.equippedArmor  = Equipment{};
    tmpPlayer.equippedImplant = Equipment{};
    std::vector<Quest> tmpQuests = quests;
    ZoneID tmpZone = zone;
    std::vector<std::string> tmpBuildings;
    SaveGameMeta tmpMeta;
    tmpMeta.loaded = true;
    tmpMeta.loadedVersion = version;

    int savedClass = -1;
    float bMax = 0, bDmg = 0, bSpd = 0, bRng = 0, bDef = 0;
    float cdEvo = 1.0f, cdFusion = 1.0f;
    Equipment loadedWeapon, loadedArmor, loadedImplant;
    int equipBagRemaining = 0;
    int invV2Remaining = 0;
    bool invV2Active = false;
    Item pendingInvItem;
    int questRemaining = 0;
    int bdgRemaining = 0;
    int ownedCosmRemaining = 0;
    int achRemaining = 0;

    std::istringstream iss(payload);
    std::string line;
    while (std::getline(iss, line)) {
        if (line.empty()) continue;
        size_t sp = line.find(' ');
        std::string key = (sp == std::string::npos) ? line : line.substr(0, sp);
        std::string val = (sp == std::string::npos) ? ""   : line.substr(sp + 1);

        try {
            if (key == "slot" || key == "saveDate") { /* metadata */ }
            else if (key == "posX")             tmpPlayer.position.x = std::stof(val);
            else if (key == "posY")             tmpPlayer.position.y = std::stof(val);
            else if (key == "health")           tmpPlayer.health = std::stof(val);
            else if (key == "maxHealth")        tmpPlayer.maxHealth = std::stof(val);
            else if (key == "attackDamage")     tmpPlayer.attackDamage = std::stof(val);
            else if (key == "attackRange")      tmpPlayer.attackRange = std::stof(val);
            else if (key == "speed")            tmpPlayer.speed = std::stof(val);
            else if (key == "defense")          tmpPlayer.defense = std::stof(val);
            else if (key == "charClass")        savedClass = std::stoi(val);
            else if (key == "baseMaxHealth")    bMax = std::stof(val);
            else if (key == "baseAttackDamage") bDmg = std::stof(val);
            else if (key == "baseSpeed")        bSpd = std::stof(val);
            else if (key == "baseAttackRange")  bRng = std::stof(val);
            else if (key == "baseDefense")      bDef = std::stof(val);
            else if (key == "level")            tmpPlayer.level = std::max(1, std::stoi(val));
            else if (key == "xp")               tmpPlayer.xp = std::max(0, std::stoi(val));
            else if (key == "xpToNext")         tmpPlayer.xpToNextLevel = std::max(1, std::stoi(val));
            else if (key == "credits")          tmpPlayer.credits = std::max(0, std::stoi(val));
            else if (key == "totalKills")       tmpPlayer.totalKills = std::max(0, std::stoi(val));
            else if (key == "gameTotalKills")   tmpMeta.gameTotalKills = std::max(0, std::stoi(val));
            else if (key == "totalDeaths")      tmpMeta.totalDeaths = std::max(0, std::stoi(val));
            else if (key == "bossesKilled")     tmpMeta.bossesKilled = std::max(0, std::stoi(val));
            else if (key == "portalsSealed")    tmpMeta.portalsSealed = std::max(0, std::stoi(val));
            else if (key == "difficultyLevel")  tmpMeta.difficultyLevel = std::clamp(std::stoi(val), 0, 4);
            else if (key == "playMinutes")      tmpMeta.playMinutes = std::max(0.0f, std::stof(val));
            else if (key == "ngPlus")           tmpMeta.ngPlus = std::max(0, std::stoi(val));
            else if (key == "zone")             tmpZone = clampZone(std::stoi(val));
            else if (key == "evolutionPath")    tmpPlayer.evolutionPath = clampEvolutionPath(std::stoi(val));
            else if (key == "evolutionTier")    tmpPlayer.evolutionTier = std::max(0, std::stoi(val));
            else if (key == "cdEvoMult")        { cdEvo = std::clamp(std::stof(val), 0.35f, 1.0f); tmpMeta.cdEvoMult = cdEvo; }
            else if (key == "cdFusionMult")     { cdFusion = std::clamp(std::stof(val), 0.35f, 1.0f); tmpMeta.cdFusionMult = cdFusion; }
            else if (key == "skillPoints")      tmpPlayer.skillPoints = std::clamp(std::stoi(val), 0, 4096);
            else if (key == "perkMask") {
                int pm = std::stoi(val);
                int maxMask = (1 << SkillTree::PERK_COUNT) - 1;
                tmpPlayer.perkMask = static_cast<uint32_t>(std::clamp(pm, 0, maxMask));
            }
            // V8 extended meta
            else if (key == "pendingLevelUps")    tmpMeta.pendingLevelUps = std::max(0, std::stoi(val));
            else if (key == "pendingEvolutions")  tmpMeta.pendingEvolutions = std::max(0, std::stoi(val));
            else if (key == "owPhase")            tmpMeta.owPhase = std::max(0, std::stoi(val));
            else if (key == "owPhaseKills")       tmpMeta.owPhaseKills = std::max(0, std::stoi(val));
            else if (key == "owKillsAtStart")     tmpMeta.owKillsAtStart = std::max(0, std::stoi(val));
            else if (key == "owBossDown")         tmpMeta.owBossDown = (std::stoi(val) != 0);
            else if (key == "storyChapter")       tmpMeta.storyChapter = std::max(1, std::stoi(val));
            else if (key == "finalBossSpawned")   tmpMeta.finalBossSpawned = (std::stoi(val) != 0);
            else if (key == "bossPowersAbsorbed") tmpMeta.bossPowersAbsorbed = std::max(0, std::stoi(val));
            else if (key == "omegaKillThreshold") tmpMeta.omegaKillThreshold = std::max(1, std::stoi(val));
            else if (key == "materialMetal")      tmpMeta.materialMetal = std::max(0, std::stoi(val));
            else if (key == "materialCarapace")   tmpMeta.materialCarapace = std::max(0, std::stoi(val));
            else if (key == "playerResources") {
                std::sscanf(val.c_str(), "%d %d %d %d %d",
                            &tmpMeta.playerResources[0], &tmpMeta.playerResources[1],
                            &tmpMeta.playerResources[2], &tmpMeta.playerResources[3],
                            &tmpMeta.playerResources[4]);
            }
            else if (key == "totalCreditsEarned") tmpMeta.totalCreditsEarned = std::max(0, std::stoi(val));
            else if (key == "cosmeticColor") {
                int has = 0, r = 255, g = 255, b = 255, a = 255;
                if (std::sscanf(val.c_str(), "%d %d %d %d %d", &has, &r, &g, &b, &a) == 5) {
                    tmpMeta.hasCosmeticColor = (has != 0);
                    tmpMeta.playerColor = { (unsigned char)std::clamp(r, 0, 255),
                                            (unsigned char)std::clamp(g, 0, 255),
                                            (unsigned char)std::clamp(b, 0, 255),
                                            (unsigned char)std::clamp(a, 0, 255) };
                }
            }
            else if (key == "ownedCosmeticsCount") {
                ownedCosmRemaining = std::clamp(std::stoi(val), 0, 128);
            }
            else if (key == "ownedCosm" && ownedCosmRemaining > 0) {
                tmpMeta.ownedCosmetics.push_back(val);
                --ownedCosmRemaining;
            }
            else if (key == "tutorialState") {
                int rg = 0, sk = 0, act = 1, st = 0;
                if (std::sscanf(val.c_str(), "%d %d %d %d", &rg, &sk, &act, &st) == 4) {
                    tmpMeta.tutorialRewardGiven = (rg != 0);
                    tmpMeta.tutorialSkipped     = (sk != 0);
                    tmpMeta.tutorialActive      = (act != 0);
                    tmpMeta.tutorialStep        = std::max(0, st);
                }
            }
            else if (key == "achUnlockedCount") {
                achRemaining = std::clamp(std::stoi(val), 0, 256);
            }
            else if (key == "achUnlocked" && achRemaining > 0) {
                tmpMeta.unlockedAchievements.push_back(val);
                --achRemaining;
            }
            else if (key == "zonesVisitedSet") tmpMeta.zonesVisitedSet = std::stoi(val);
            else if (key == "threatLevel")     tmpMeta.threatLevel = std::max(1, std::stoi(val));
            else if (key == "worldSeed")       tmpMeta.worldSeed = static_cast<unsigned>(std::strtoul(val.c_str(), nullptr, 10));
            // V8 full equipment
            else if (key == "weaponV8")  loadedWeapon  = parseEquipFull(val);
            else if (key == "armorV8")   loadedArmor   = parseEquipFull(val);
            else if (key == "implantV8") loadedImplant = parseEquipFull(val);
            else if (key == "equipBagV8Count") {
                equipBagRemaining = std::clamp(std::stoi(val), 0, 4096);
                tmpPlayer.equipBag.clear();
            }
            else if (key == "equipBagV8" && equipBagRemaining > 0) {
                Equipment eq = parseEquipFull(val);
                if (!eq.isEmpty()) tmpPlayer.equipBag.push_back(eq);
                --equipBagRemaining;
            }
            // Legacy V4-V7 equipment fallback
            else if (key == "weaponId" || key == "weaponName")   loadedWeapon  = resolveEquipById(val.c_str());
            else if (key == "armorId"  || key == "armorName")    loadedArmor   = resolveEquipById(val.c_str());
            else if (key == "implantId"|| key == "implantName")  loadedImplant = resolveEquipById(val.c_str());
            else if (key == "weaponUpgrade")    loadedWeapon.upgradeLevel  = std::clamp(std::stoi(val), 0, 3);
            else if (key == "weaponPrimary")    loadedWeapon.primary       = std::stof(val);
            else if (key == "weaponSecondary")  loadedWeapon.secondary     = std::stof(val);
            else if (key == "armorUpgrade")     loadedArmor.upgradeLevel   = std::clamp(std::stoi(val), 0, 3);
            else if (key == "armorPrimary")     loadedArmor.primary        = std::stof(val);
            else if (key == "armorSecondary")   loadedArmor.secondary      = std::stof(val);
            else if (key == "implantUpgrade")   loadedImplant.upgradeLevel = std::clamp(std::stoi(val), 0, 3);
            else if (key == "implantPrimary")   loadedImplant.primary      = std::stof(val);
            else if (key == "implantSecondary") loadedImplant.secondary    = std::stof(val);
            else if (key == "equipBagCount") {
                equipBagRemaining = std::clamp(std::stoi(val), 0, 4096);
                tmpPlayer.equipBag.clear();
            }
            else if (key == "equipBag" && equipBagRemaining > 0) {
                char buf[128] = {}; int up = 0, slotInt = 0; float pri = 0, sec = 0;
                if (std::sscanf(val.c_str(), "%127s %d %f %f %d", buf, &up, &pri, &sec, &slotInt) == 5) {
                    Equipment eq = resolveEquipById(buf);
                    if (!eq.isEmpty()) {
                        eq.upgradeLevel = std::clamp(up, 0, 3);
                        eq.primary = pri; eq.secondary = sec;
                        if (slotInt >= 0 && slotInt <= static_cast<int>(EquipSlot::Implant))
                            eq.slot = static_cast<EquipSlot>(slotInt);
                        tmpPlayer.equipBag.push_back(eq);
                    }
                }
                --equipBagRemaining;
            }
            // Quests
            else if (key == "questCount") {
                questRemaining = std::clamp(std::stoi(val), 0, 4096);
            }
            else if (key == "quest" && questRemaining > 0) {
                char qid[64] = {}; int cur = 0, comp = 0, rew = 0;
                if (std::sscanf(val.c_str(), "%63s %d %d %d", qid, &cur, &comp, &rew) == 4) {
                    for (auto& q : tmpQuests) {
                        if (q.id == std::string(qid)) {
                            q.current = std::max(0, cur);
                            q.completed = (comp != 0);
                            q.rewardGiven = (rew != 0);
                            break;
                        }
                    }
                }
                --questRemaining;
            }
            // Legacy inventory
            else if (key == "inventory") {
                std::istringstream iv(val);
                int invSz = 0; iv >> invSz;
                invSz = std::clamp(invSz, 0, 4096);
                tmpPlayer.inventory.clear();
                for (int i = 0; i < invSz; ++i) {
                    int type = 0;
                    if (!(iv >> type)) break;
                    if (type < 0 || type >= ITEM_TYPE_COUNT) continue;
                    Item item;
                    item.position = tmpPlayer.position;
                    item.initFromType(static_cast<ItemType>(type));
                    item.pickedUp = true;
                    tmpPlayer.inventory.push_back(item);
                }
            }
            // Inventory V2 (properly reconstructs canonical name/color/rarityColor)
            else if (key == "inventoryV2") {
                invV2Remaining = std::clamp(std::stoi(val), 0, 4096);
                tmpPlayer.inventory.clear();
            }
            else if (key == "invItm" && invV2Remaining > 0) {
                int type = 0, rarity = 0, value = 0;
                float bd = 0, bh = 0, bs = 0, bdef = 0, bc = 0, bv = 0;
                if (std::sscanf(val.c_str(), "%d %d %d %f %f %f %f %f %f",
                                &type, &rarity, &value, &bd, &bh, &bs, &bdef, &bc, &bv) == 9) {
                    pendingInvItem = Item{};
                    pendingInvItem.position = tmpPlayer.position;
                    ItemType safeType = (type >= 0 && type < ITEM_TYPE_COUNT)
                        ? static_cast<ItemType>(type) : ItemType::ScrapMetal;
                    pendingInvItem.initFromType(safeType);
                    if (rarity >= 0 && rarity <= (int)ItemRarity::Omega)
                        pendingInvItem.rarity = static_cast<ItemRarity>(rarity);
                    pendingInvItem.rarityColor = Item::rarityToColor(pendingInvItem.rarity);
                    pendingInvItem.value = value;
                    pendingInvItem.bonusDamage = bd;
                    pendingInvItem.bonusHealth = bh;
                    pendingInvItem.bonusSpeed = bs;
                    pendingInvItem.bonusDefense = bdef;
                    pendingInvItem.bonusCrit = bc;
                    pendingInvItem.bonusVampirism = bv;
                    pendingInvItem.pickedUp = true;
                    invV2Active = true;
                }
            }
            else if (key == "invPrefix" && invV2Active) {
                pendingInvItem.affixPrefix = val;
            }
            else if (key == "invSuffix" && invV2Active) {
                pendingInvItem.affixSuffix = val;
            }
            else if (key == "invBaseName" && invV2Active) {
                if (!val.empty()) pendingInvItem.baseName = val;
                std::string rebuilt;
                if (!pendingInvItem.affixPrefix.empty()) rebuilt += pendingInvItem.affixPrefix + " ";
                rebuilt += pendingInvItem.baseName.empty() ? pendingInvItem.name : pendingInvItem.baseName;
                if (!pendingInvItem.affixSuffix.empty()) rebuilt += " " + pendingInvItem.affixSuffix;
                pendingInvItem.name = rebuilt;
                pendingInvItem.affixCount =
                    (!pendingInvItem.affixPrefix.empty() ? 1 : 0) +
                    (!pendingInvItem.affixSuffix.empty() ? 1 : 0);
                tmpPlayer.inventory.push_back(pendingInvItem);
                invV2Active = false;
                --invV2Remaining;
            }
            // Buildings
            else if (key == "buildingLineCount") {
                bdgRemaining = std::clamp(std::stoi(val), 0, 8192);
                tmpBuildings.clear();
            }
            else if (key == "bdg" && bdgRemaining > 0) {
                tmpBuildings.push_back(val);
                --bdgRemaining;
            }
        } catch (...) {
            // Skip malformed single line gracefully without crashing
        }
    }

    // Legacy < V8 coordinate migration: old hub was (4096, 4096), new hub is (12288, 12288)
    if (version < 8) {
        const float shift = 8192.0f;
        tmpPlayer.position.x += shift;
        tmpPlayer.position.y += shift;
        tmpMeta.coordMigrated = true;
        for (auto& bl : tmpBuildings) {
            if (bl.rfind("bld ", 0) == 0 || bl.rfind("tnk ", 0) == 0 || bl.rfind("sol ", 0) == 0) {
                std::istringstream bis(bl);
                std::string tag; float x = 0, y = 0;
                if (bis >> tag >> x >> y) {
                    std::string rest;
                    std::getline(bis, rest);
                    std::ostringstream bos;
                    bos << tag << " " << (x + shift) << " " << (y + shift) << rest;
                    bl = bos.str();
                }
            }
        }
    }

    tmpPlayer.cdEvoMult = cdEvo;
    tmpPlayer.cdFusionMult = cdFusion;
    if (savedClass >= 0) {
        float keepHealth = tmpPlayer.health;
        tmpPlayer.loadSavedProgress(clampCharacterClass(savedClass), bMax, bDmg, bSpd, bRng, bDef);
        tmpPlayer.health = (keepHealth > 0.0f && keepHealth <= tmpPlayer.maxHealth)
            ? keepHealth : tmpPlayer.maxHealth;
    }
    // Equip cleanly without pushing stale gear into equipBag
    tmpPlayer.equippedWeapon  = loadedWeapon;
    tmpPlayer.equippedArmor   = loadedArmor;
    tmpPlayer.equippedImplant = loadedImplant;
    tmpPlayer.applyEquipmentStats();
    tmpPlayer.refreshSkillVectors();

    // Atomic commit into live game objects
    player = std::move(tmpPlayer);
    quests = std::move(tmpQuests);
    zone = tmpZone;
    if (buildingLinesOut) *buildingLinesOut = std::move(tmpBuildings);
    if (gameTotalKillsOut) *gameTotalKillsOut = tmpMeta.gameTotalKills;
    if (ngPlusOut) *ngPlusOut = tmpMeta.ngPlus;
    if (metaOut) *metaOut = std::move(tmpMeta);
    return true;
}

// ─── Slot utilities ───────────────────────────────────────────────────────────

bool SaveManager::hasSave(int slot) {
    if (!isValidSlot(slot)) return false;
    std::string path = slotPath(slot);
    FILE* f = std::fopen(path.c_str(), "rb");
    if (f) { std::fclose(f); return true; }
    if (slot == 0) {
        f = std::fopen(saveFile, "rb");
        if (f) { std::fclose(f); return true; }
    }
    return false;
}

void SaveManager::deleteSave(int slot) {
    if (!isValidSlot(slot)) return;
    std::string path = slotPath(slot);
    std::remove(path.c_str());
}

SaveSlotInfo SaveManager::getSlotInfo(int slot) {
    SaveSlotInfo info;
    info.slot = slot;
    if (!isValidSlot(slot)) return info;
    std::string path = slotPath(slot);
    FILE* f = std::fopen(path.c_str(), "rb");
    if (slot == 0 && !f) f = std::fopen(saveFile, "rb");
    if (!f) { info.exists = false; return info; }
    info.exists = true;

    std::string raw;
    char buf[1024];
    size_t nr;
    while ((nr = std::fread(buf, 1, sizeof(buf), f)) > 0) raw.append(buf, nr);
    std::fclose(f);
    raw = stripCR(raw);

    std::istringstream iss(raw);
    std::string line;
    std::getline(iss, line); // header
    while (std::getline(iss, line)) {
        size_t sp = line.find(' ');
        if (sp == std::string::npos) continue;
        std::string key = line.substr(0, sp);
        std::string val = line.substr(sp + 1);
        try {
            if      (key == "level")       info.playerLevel = std::stoi(val);
            else if (key == "totalKills")  info.totalKills  = std::stoi(val);
            else if (key == "zone")        info.currentZone = std::stoi(val);
            else if (key == "playMinutes") info.playMinutes = std::stof(val);
            else if (key == "saveDate")    info.saveDate    = val;
        } catch (...) {}
    }
    return info;
}

void SaveManager::renderSaveSlots(int screenW, int screenH, int highlightSlot) {
    Color neon = {0,235,255,255};
    Color amber = {255,180,40,255};
    int panW=540, panH=300;
    int panX=(screenW-panW)/2, panY=(screenH-panH)/2;

    DrawRectangle(panX,panY,panW,panH,ColorAlpha(Color{7,13,28,255},0.97f));
    int cc=10;
    DrawLine(panX+cc,panY,     panX+panW-cc,panY,     neon);
    DrawLine(panX,   panY+cc,  panX,   panY+panH-cc,  neon);
    DrawLine(panX+cc,panY+panH,panX+panW-cc,panY+panH, neon);
    DrawLine(panX+panW,panY+cc,panX+panW,panY+panH-cc,neon);
    DrawLine(panX,   panY+cc,  panX+cc,panY,     neon);
    DrawLine(panX+panW-cc,panY,panX+panW,panY+cc,neon);
    DrawLine(panX,   panY+panH-cc,panX+cc,panY+panH, neon);
    DrawLine(panX+panW-cc,panY+panH,panX+panW,panY+panH-cc, neon);
    DrawRectangle(panX,panY,panW,2,ColorAlpha(neon,0.6f+0.4f*std::sin((float)GetTime()*1.7f)));

    const char* t = "SELECIONAR SAVE";
    int tFont=20, tw=UiFont::measure(t,tFont);
    UiFont::draw(t, panX+(panW-tw)/2, panY+12, tFont, ColorAlpha(neon,0.95f));
    DrawLine(panX+14,panY+40,panX+panW-14,panY+40,ColorAlpha(neon,0.35f));
    DrawRectangle(panX+panW/2-3,panY+37,6,6,ColorAlpha(amber,0.9f));

    for (int s=0;s<SAVE_SLOTS;++s) {
        SaveSlotInfo info = getSlotInfo(s);
        int sy = panY + 50 + s*74;
        bool sel = (s==highlightSlot);

        Color bg = sel ? Color{10,24,46,255} : Color{9,15,32,255};
        DrawRectangle(panX+12, sy, panW-24, 66, ColorAlpha(bg, sel?0.94f:0.72f));
        DrawRectangle(panX+12, sy, 3, 66, ColorAlpha(sel?amber:neon, sel?1.0f:0.4f));
        int c2=6;
        Color brd = sel ? neon : ColorAlpha(neon,0.28f);
        DrawLine(panX+12+c2,sy,     panX+panW-12-c2,sy,     brd);
        DrawLine(panX+12+c2,sy+66,  panX+panW-12-c2,sy+66,  brd);
        if (sel) {
            float p=0.5f+0.5f*std::sin((float)GetTime()*3.5f);
            DrawLine(panX+12,sy,  panX+12+c2,sy,    ColorAlpha(neon,p));
            DrawLine(panX+12,sy,  panX+12,sy+c2,    ColorAlpha(neon,p));
            DrawLine(panX+panW-12-c2,sy, panX+panW-12,sy, ColorAlpha(neon,p));
            DrawLine(panX+panW-12,sy,   panX+panW-12,sy+c2, ColorAlpha(neon,p));
            DrawLine(panX+12,sy+66-c2, panX+12,sy+66, ColorAlpha(neon,p));
            DrawLine(panX+12,sy+66, panX+12+c2,sy+66, ColorAlpha(neon,p));
            DrawLine(panX+panW-12,sy+66-c2, panX+panW-12,sy+66, ColorAlpha(neon,p));
            DrawLine(panX+panW-12-c2,sy+66, panX+panW-12,sy+66, ColorAlpha(neon,p));
        }

        UiFont::draw(TextFormat("SLOT %d", s+1), panX+24, sy+7, 15,
                 sel ? Color{235,245,255,255} : ColorAlpha({170,190,215,255},0.85f));

        if (info.exists) {
            UiFont::draw(TextFormat("Level %d  |  %d kills  |  %.0f min",
                     info.playerLevel, info.totalKills, info.playMinutes),
                     panX+24, sy+28, 12, ColorAlpha(neon,0.92f));
            UiFont::draw(info.saveDate.c_str(), panX+24, sy+48, 11, ColorAlpha({140,165,195,255},0.6f));
        } else {
            UiFont::draw("--- vazio ---", panX+24, sy+30, 13, ColorAlpha({150,170,195,255},0.4f));
        }

        if (info.exists && sel)
            UiFont::draw("[DEL] apagar", panX+panW-140, sy+48, 11, ColorAlpha({255,90,90,255},0.85f));
    }

    UiFont::draw("[1/2/3] escolher   [ENTER] carregar   [ESC] voltar",
             panX+12, panY+panH-24, 12, ColorAlpha({170,190,215,255},0.55f));
}

// ─── Legacy wrapper ──────────────────────────────────────────────────────────

bool SaveManager::exists() {
    return hasSave(0);
}
