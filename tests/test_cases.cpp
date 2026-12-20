// Casos de teste das regras PURAS do jogo — sem janela raylib.
// Roda em: cmake --build build --config Release --target darknet_tests
//          ./build/Release/darknet_tests.exe   (ou: ctest --test-dir build -C Release)
//
// Neste TU entra a raylib (via headers do jogo) MAS NAO a implementacao do
// doctest — por isso nao ha conflito com <windows.h> (ver tests/test_main.cpp).
#include "CraftingSystem.h"
#include "Enemy.h"
#include "EnemyDirector.h"
#include "EnemyProjectile.h"
#include "Equipment.h"
#include "SaveManager.h"
#include "Player.h"
#include "Projectile.h"
#include "Quest.h"
#include "SkillTree.h"
#include "Tilemap.h"
#include "BotController.h"
#include "AnomalyPortal.h"
#include "BuildingSystem.h"
#include "InfernoZone.h"
#include "InputMap.h"
#include "AudioManager.h"
#include "Loc.h"
#include "WorldEvent.h"
#include "EndgameMode.h"
#include "CrashLog.h"
#include "Codex.h"
#include "ContentMod.h"
#include "DestructibleProp.h"
#include "Companion.h"
#include "../integration/steam/SteamIntegration.h"

#include <doctest/doctest.h>
#include <raymath.h>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

// Global definido em Game.cpp no jogo; Enemy.cpp referencia via `extern`.
// Nos testes nao capturamos voxel, entao fica false.
bool g_voxelCapture = false;

// RAII temp working directory so SaveManager/InputMap tests never touch repo saves/.
struct ScopedTempCwd {
    std::filesystem::path prev;
    std::filesystem::path dir;
    ScopedTempCwd() {
        prev = std::filesystem::current_path();
        auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        dir = std::filesystem::temp_directory_path() / ("kronosfall_test_" + std::to_string(stamp));
        std::filesystem::create_directories(dir / "saves");
        std::filesystem::current_path(dir);
    }
    ~ScopedTempCwd() {
        std::error_code ec;
        std::filesystem::current_path(prev, ec);
        std::filesystem::remove_all(dir, ec);
    }
};

// ── Helpers ──────────────────────────────────────────────────────────────────
static std::vector<Item> makeBag(ItemType t, int n) {
    std::vector<Item> bag;
    for (int i = 0; i < n; ++i) { Item it{}; it.type = t; bag.push_back(it); }
    return bag;
}

static void appendTo(std::vector<Item>& bag, ItemType t, int n) {
    for (int i = 0; i < n; ++i) { Item it{}; it.type = t; bag.push_back(it); }
}

// ── CraftingSystem ───────────────────────────────────────────────────────────

TEST_CASE("CraftingSystem::canCraft - materiais suficientes e insuficientes") {
    CraftingSystem cs;
    cs.buildRecipes();
    REQUIRE(!cs.recipes.empty());

    // "Faca de Combate": 3x MetalScrap
    int idx = -1;
    for (int i = 0; i < (int)cs.recipes.size(); ++i)
        if (cs.recipes[i].name == "Faca de Combate") { idx = i; break; }
    REQUIRE(idx >= 0);

    std::vector<Item> bag;
    CHECK_FALSE(cs.canCraft(bag, idx));                    // bag vazia
    bag = makeBag(ItemType::MetalScrap, 2);
    CHECK_FALSE(cs.canCraft(bag, idx));                    // 2 < 3
    appendTo(bag, ItemType::MetalScrap, 1);
    CHECK(cs.canCraft(bag, idx));                          // exato: 3
    appendTo(bag, ItemType::MetalScrap, 5);
    CHECK(cs.canCraft(bag, idx));                          // sobra nao atrapalha
}

TEST_CASE("CraftingSystem::canCraft - receita multi-ingrediente e indice invalido") {
    CraftingSystem cs;
    cs.buildRecipes();

    // "Lancador Acido": 3x AlienCarapace + 1x PlasmaCore
    int idx = -1;
    for (int i = 0; i < (int)cs.recipes.size(); ++i)
        if (cs.recipes[i].name == "Lancador Acido") { idx = i; break; }
    REQUIRE(idx >= 0);

    std::vector<Item> bag = makeBag(ItemType::AlienCarapace, 3);
    CHECK_FALSE(cs.canCraft(bag, idx));                    // falta PlasmaCore
    appendTo(bag, ItemType::PlasmaCore, 1);
    CHECK(cs.canCraft(bag, idx));                          // completo

    CHECK_FALSE(cs.canCraft(bag, -1));                     // indices invalidos
    CHECK_FALSE(cs.canCraft(bag, (int)cs.recipes.size()));
}

TEST_CASE("CraftingSystem::countMaterial conta so o tipo pedido") {
    std::vector<Item> bag = makeBag(ItemType::MetalScrap, 4);
    appendTo(bag, ItemType::NanoFiber, 2);

    CHECK(CraftingSystem::countMaterial(bag, ItemType::MetalScrap) == 4);
    CHECK(CraftingSystem::countMaterial(bag, ItemType::NanoFiber) == 2);
    CHECK(CraftingSystem::countMaterial(bag, ItemType::OmegaEssence) == 0);
}

TEST_CASE("CraftingSystem::getFilteredIndices filtra por categoria") {
    CraftingSystem cs;
    cs.buildRecipes();

    cs.selectedCategory = CraftCategory::All;
    CHECK((int)cs.getFilteredIndices().size() == (int)cs.recipes.size());

    cs.selectedCategory = CraftCategory::Weapons;
    auto weapons = cs.getFilteredIndices();
    REQUIRE(!weapons.empty());
    CHECK(weapons.size() < cs.recipes.size());
    for (int i : weapons)
        CHECK(cs.recipes[i].category == CraftCategory::Weapons);
}

// ── Enemy: classificacao de tipo (pura, inline no header) ────────────────────

TEST_CASE("Enemy::isBoss classifica todos os bosses") {
    CHECK(Enemy({0,0}, EnemyType::Boss).isBoss());
    CHECK(Enemy({0,0}, EnemyType::AlienBoss).isBoss());
    CHECK(Enemy({0,0}, EnemyType::OmegaBoss).isBoss());
    CHECK(Enemy({0,0}, EnemyType::PoltergeistBoss).isBoss());
    CHECK(Enemy({0,0}, EnemyType::ZombieLord).isBoss());
    CHECK(Enemy({0,0}, EnemyType::VoidColossus).isBoss());
    CHECK(Enemy({0,0}, EnemyType::FrostWyrm).isBoss());
    CHECK(Enemy({0,0}, EnemyType::InfernoHerald).isBoss());
    CHECK(Enemy({0,0}, EnemyType::VolcanicTitan).isBoss());
    CHECK(Enemy({0,0}, EnemyType::Leviathan).isBoss());

    CHECK_FALSE(Enemy({0,0}, EnemyType::Scout).isBoss());
    CHECK_FALSE(Enemy({0,0}, EnemyType::Tank).isBoss());
    CHECK_FALSE(Enemy({0,0}, EnemyType::Kamikaze).isBoss());
    CHECK_FALSE(Enemy({0,0}, EnemyType::GhostElite).isBoss()); // elite != boss
}

TEST_CASE("Enemy sobrenatural vs flutuante (zumbis NAO flutuam)") {
    Enemy ghost({0,0}, EnemyType::Ghost);
    CHECK(ghost.isSupernatural());
    CHECK(ghost.isFloating());

    Enemy wraith({0,0}, EnemyType::ShadowWraith);
    CHECK(wraith.isSupernatural());
    CHECK(wraith.isFloating());

    Enemy zombie({0,0}, EnemyType::Zombie);
    CHECK(zombie.isSupernatural());
    CHECK_FALSE(zombie.isFloating());   // corporeo: anda no chao

    Enemy scout({0,0}, EnemyType::Scout);
    CHECK_FALSE(scout.isSupernatural());
    CHECK_FALSE(scout.isFloating());
}

TEST_CASE("Enemy::getGlobalScaling - base, bonus e cap de +300%") {
    CHECK(Enemy::getGlobalScaling(0, 0) == doctest::Approx(1.0));
    CHECK(Enemy::getGlobalScaling(50, 0) == doctest::Approx(1.05));  // 1 grupo de 50 kills
    CHECK(Enemy::getGlobalScaling(0, 10) == doctest::Approx(1.8));   // 10 * 0.08
    CHECK(Enemy::getGlobalScaling(100, 5) == doctest::Approx(1.5));  // 0.10 + 0.40
    CHECK(Enemy::getGlobalScaling(100000, 1000) == doctest::Approx(4.0)); // cap 4.0
}

TEST_CASE("Enemy::takeDamage - morte, loot e clamp de HP") {
    Enemy e({0,0}, EnemyType::Scout);
    CHECK_FALSE(e.isDead());

    e.takeDamage(e.maxHealth + 50.0f);   // overkill
    CHECK(e.health == doctest::Approx(0.0)); // clamp em 0
    CHECK(e.isDead());
    CHECK(e.shouldDropLoot());

    e.markLootDropped();
    CHECK_FALSE(e.shouldDropLoot());     // loot so dropa uma vez
}

// ── Equipment: matematica de upgrade (inline no header) ──────────────────────

TEST_CASE("Equipment - stats efetivos escalam +30% por nivel de upgrade") {
    Equipment w = EDB::rifleEnergia();   // primary 35, secondary 40
    CHECK(w.getEffectivePrimary()   == doctest::Approx(35.0));
    CHECK(w.getEffectiveSecondary() == doctest::Approx(40.0));

    w.upgradeLevel = 1;
    CHECK(w.getEffectivePrimary()   == doctest::Approx(45.5));
    w.upgradeLevel = 3;
    CHECK(w.getEffectivePrimary()   == doctest::Approx(66.5));
    CHECK(w.getEffectiveSecondary() == doctest::Approx(76.0));
}

TEST_CASE("Equipment - custo de upgrade e canUpgrade") {
    Equipment w = EDB::pistolaPlas();
    CHECK(w.canUpgrade());
    CHECK(w.upgradeCost() == 100);
    w.upgradeLevel = 1;
    CHECK(w.upgradeCost() == 300);
    w.upgradeLevel = 2;
    CHECK(w.upgradeCost() == 600);
    w.upgradeLevel = 3;
    CHECK(w.upgradeCost() == 0);
    CHECK_FALSE(w.canUpgrade());         // maximo atingido

    Equipment vazio;
    CHECK(vazio.isEmpty());
    CHECK_FALSE(vazio.canUpgrade());     // slot vazio nao upa
}

// ── SaveManager: roundtrip V5 (slot) ─────────────────────────────────────────

TEST_CASE("SaveManager - save/load roundtrip preserva estado completo (V8)") {
    ScopedTempCwd tmp;
    const int slot = 2;
    SaveManager::deleteSave(slot);

    Player p;
    p.position = {123.0f, 456.0f};
    p.applyClass(CharacterClass::Mago);
    p.health = p.maxHealth;
    p.level = 7;
    p.xp = 2500;
    p.xpToNextLevel = 3200;
    p.credits = 9876;
    p.totalKills = 123;

    Equipment w = EDB::rifleEnergia(); w.upgradeLevel = 2; w.primary = 50; w.secondary = 70;
    Equipment a = EDB::armaduraAvan(); a.upgradeLevel = 1; a.primary = 150; a.secondary = 20;
    Equipment i = EDB::neuralLink();   i.upgradeLevel = 3; i.primary = 55; i.secondary = 1.8f;
    p.equipItem(w);
    p.equipItem(a);
    p.equipItem(i);

    p.equipBag.push_back(EDB::pistolaPlas());
    p.equipBag.back().upgradeLevel = 1;
    p.equipBag.push_back(EDB::exoesqueleto());

    p.inventory.clear();
    for (int k = 0; k < 5; ++k) {
        Item it{}; it.type = ItemType::MetalScrap; it.rarity = ItemRarity::Common; p.inventory.push_back(it);
    }
    {
        Item leg{}; leg.type = ItemType::PlasmaRifle; leg.rarity = ItemRarity::Legendary;
        leg.value = 5000; leg.bonusDamage = 25; leg.bonusCrit = 0.15f;
        leg.affixPrefix = "Flamejante"; leg.affixSuffix = "do Tita"; leg.baseName = "Rifle de Plasma";
        p.inventory.push_back(leg);
    }

    std::vector<Quest> quests;
    Quest qa("q_teste_a", "A", "d", "npc", QuestType::Kill, 10);
    qa.current = 6; qa.completed = false; qa.rewardGiven = false;
    Quest qb("q_teste_b", "B", "d", "npc", QuestType::KillBoss, 1);
    qb.current = 1; qb.completed = true; qb.rewardGiven = true;
    quests.push_back(qa); quests.push_back(qb);

    SaveManager::save(p, quests, ZoneID::Cemetery, slot, 45.5f, 123,
                      2, 5, 9, 3, 777, nullptr, 2);   // ngPlus = 2 (NG++)

    Player loaded;
    std::vector<Quest> loadedQuests;
    loadedQuests.push_back(Quest("q_teste_a", "A", "d", "npc", QuestType::Kill, 10));
    loadedQuests.push_back(Quest("q_teste_b", "B", "d", "npc", QuestType::KillBoss, 1));
    ZoneID loadedZone = ZoneID::LARuins;
    int loadedGameTotalKills = 0;
    int loadedNgPlus = -1;

    REQUIRE(SaveManager::load(loaded, loadedQuests, loadedZone, slot, &loadedGameTotalKills, nullptr, &loadedNgPlus));
    REQUIRE(SaveManager::hasSave(slot));

    SaveSlotInfo info = SaveManager::getSlotInfo(slot);
    CHECK(info.exists);
    CHECK(info.playerLevel == 7);
    CHECK(info.playMinutes == doctest::Approx(45.5f));

    // Player core
    CHECK(loaded.position.x == doctest::Approx(123.0f));
    CHECK(loaded.position.y == doctest::Approx(456.0f));
    CHECK(loaded.level == 7);
    CHECK(loaded.xp == 2500);
    CHECK(loaded.credits == 9876);
    CHECK(loaded.getCharClass() == CharacterClass::Mago);
    CHECK(loaded.totalKills == 123);
    CHECK(static_cast<int>(loadedZone) == static_cast<int>(ZoneID::Cemetery));
    CHECK(loadedGameTotalKills == 777);
    CHECK(loadedNgPlus == 2);   // NG+ persistido no save V7

    // Equipment resolvido por ID estavel + upgrade/primary/secondary
    CHECK(loaded.equippedWeapon.id == EDB::rifleEnergia().id);
    CHECK(loaded.equippedWeapon.upgradeLevel == 2);
    CHECK(loaded.equippedWeapon.primary == doctest::Approx(50.0f));
    CHECK(loaded.equippedWeapon.secondary == doctest::Approx(70.0f));
    CHECK(loaded.equippedArmor.upgradeLevel == 1);
    CHECK(loaded.equippedImplant.upgradeLevel == 3);

    // EquipBag
    REQUIRE(loaded.equipBag.size() == 2);
    CHECK(loaded.equipBag[0].id == EDB::pistolaPlas().id);
    CHECK(loaded.equipBag[0].upgradeLevel == 1);
    CHECK(loaded.equipBag[1].id == EDB::exoesqueleto().id);

    // Inventory (raridade/afixos preservados)
    REQUIRE(loaded.inventory.size() == 6);
    const Item& legLoaded = loaded.inventory.back();
    CHECK(legLoaded.type == ItemType::PlasmaRifle);
    CHECK(legLoaded.rarity == ItemRarity::Legendary);
    CHECK(legLoaded.value == 5000);
    CHECK(legLoaded.bonusDamage == doctest::Approx(25.0f));
    CHECK(legLoaded.bonusCrit == doctest::Approx(0.15f));
    CHECK(legLoaded.affixPrefix == "Flamejante");
    CHECK(legLoaded.affixSuffix == "do Tita");
    CHECK(legLoaded.baseName == "Rifle de Plasma");

    // Quests (match por id, estado restaurado)
    REQUIRE(loadedQuests.size() == 2);
    CHECK(loadedQuests[0].current    == 6);
    CHECK_FALSE(loadedQuests[0].completed);
    CHECK(loadedQuests[1].current    == 1);
    CHECK(loadedQuests[1].completed);
    CHECK(loadedQuests[1].rewardGiven);

    SaveManager::deleteSave(slot);
    CHECK_FALSE(SaveManager::hasSave(slot));
}

TEST_CASE("SaveManager - V4 legado carrega equipamento por nome e migra coordenadas (+8192)") {
    ScopedTempCwd tmp;
    const int slot = 1;
    SaveManager::deleteSave(slot);

    // Grava um save V4 a mao: IDs antigos nao existiam, equipamento por nome.
    std::string path = std::string("saves/darknet_slot1.txt");
    {
        FILE* f = fopen(path.c_str(), "w");
        REQUIRE(f != nullptr);
        fprintf(f, "DARKNET_SAVE_V4\nslot 1\nsaveDate 2026-08-21 10:00:00\n");
        fprintf(f, "posX 10.0\nposY 20.0\nhealth 80.0\nmaxHealth 100.0\n");
        fprintf(f, "attackDamage 15.0\nattackRange 90.0\nspeed 250.0\ndefense 0.0\n");
        fprintf(f, "charClass 0\nlevel 3\nxp 150\nxpToNext 300\ncredits 500\nzone 4\n");
        fprintf(f, "weaponName Pistola Plasma\narmorName Colete Militar\nimplantName none\n");
        fprintf(f, "questCount 0\ninventory 0\n");
        fclose(f);
    }

    Player loaded;
    std::vector<Quest> quests;
    ZoneID zone = ZoneID::LARuins;
    REQUIRE(SaveManager::load(loaded, quests, zone, slot));

    CHECK(loaded.equippedWeapon.id == EDB::pistolaPlas().id);
    CHECK(loaded.equippedArmor.id   == EDB::coleteMilitar().id);
    CHECK(loaded.equippedImplant.isEmpty());
    CHECK(loaded.level == 3);
    CHECK(loaded.credits == 500);
    // Legacy < V8 saves migrate coordinates from (4096,4096) center to (12288,12288).
    CHECK(loaded.position.x == doctest::Approx(10.0f + 8192.0f));
    CHECK(loaded.position.y == doctest::Approx(20.0f + 8192.0f));

    SaveManager::deleteSave(slot);
}

TEST_CASE("SaveManager - valores de enum fora da faixa sao clampados") {
    ScopedTempCwd tmp;
    const int slot = 2;
    SaveManager::deleteSave(slot);

    {
        FILE* f = fopen("saves/darknet_slot2.txt", "w");
        REQUIRE(f != nullptr);
        fprintf(f, "DARKNET_SAVE_V6\nslot 2\nsaveDate 2026-09-05 10:00:00\n");
        fprintf(f, "posX 10.0\nposY 20.0\nhealth 80.0\nmaxHealth 100.0\n");
        fprintf(f, "attackDamage 15.0\nattackRange 90.0\nspeed 250.0\ndefense 0.0\n");
        fprintf(f, "charClass 99\nlevel 1\nxp 0\nxpToNext 100\ncredits 0\nzone 9999\n");
        fprintf(f, "evolutionPath -5\nevolutionTier 0\nskillPoints 0\nperkMask 0\n");
        fprintf(f, "weaponId none\narmorId none\nimplantId none\n");
        fprintf(f, "questCount 0\ninventory 0\n");
        fclose(f);
    }

    Player loaded;
    std::vector<Quest> quests;
    ZoneID zone = ZoneID::LARuins;
    REQUIRE(SaveManager::load(loaded, quests, zone, slot));

    CHECK(static_cast<int>(zone) <= static_cast<int>(ZoneID::InfernoZone));
    CHECK(loaded.evolutionPath == EvolutionPath::None);
    CHECK(static_cast<int>(loaded.getCharClass()) < static_cast<int>(CharacterClass::COUNT));
    CHECK(loaded.position.x == doctest::Approx(10.0f + 8192.0f));
    CHECK(loaded.position.y == doctest::Approx(20.0f + 8192.0f));

    SaveManager::deleteSave(slot);
    CHECK_FALSE(SaveManager::hasSave(slot));
}

TEST_CASE("SaveManager - V8 crafted eq, inventory reconstruction, exists(slot0), meta, corrupted checksum") {
    ScopedTempCwd tmp;

    CraftingSystem cs;
    cs.buildRecipes();
    REQUIRE(!cs.recipes.empty());
    // Find a crafted weapon recipe whose name contains spaces.
    Equipment crafted{};
    for (const auto& r : cs.recipes) {
        if (!r.resultEquip.isEmpty() && r.resultEquip.name.find(' ') != std::string::npos) {
            crafted = r.resultEquip;
            break;
        }
    }
    REQUIRE(!crafted.isEmpty());
    crafted.affixPrefix = "Flamejante";
    crafted.affixSuffix = "do Tita";
    crafted.bonusVampirism = 0.08f;
    crafted.bonusCrit = 0.12f;

    Player p;
    p.applyClass(CharacterClass::Soldado);
    p.position = {12288.0f, 12288.0f};
    p.level = 5;
    p.credits = 1337;
    p.equipItem(crafted);
    Item scrap{};
    scrap.initFromType(ItemType::MetalScrap);
    p.inventory.push_back(scrap);

    SaveGameMeta meta;
    meta.difficultyLevel = 2;
    meta.totalDeaths = 1;
    meta.bossesKilled = 3;
    meta.ownedCosmetics = {"skin_neon", "pet_drone"};
    meta.unlockedAchievements = {"first_kill", "boss_slayer"};
    meta.tutorialActive = false;
    meta.tutorialSkipped = true;
    meta.tutorialStep = 4;
    meta.zonesVisitedSet = 0x1F;
    meta.threatLevel = 4;
    meta.worldSeed = 424242u;

    std::vector<Quest> qs;
    SaveManager::save(p, qs, ZoneID::InfernoZone, 0, 12.0f, 55, 1, 3, 2, 2, 55, nullptr, 1, &meta);
    CHECK(SaveManager::exists());
    CHECK(SaveManager::hasSave(0));

    Player loaded;
    std::vector<Quest> loadedQs;
    ZoneID z = ZoneID::LARuins;
    SaveGameMeta loadedMeta;
    REQUIRE(SaveManager::load(loaded, loadedQs, z, 0, nullptr, nullptr, nullptr, &loadedMeta));
    CHECK(z == ZoneID::InfernoZone);
    CHECK(loaded.equippedWeapon.id == crafted.id);
    CHECK(loaded.equippedWeapon.name == crafted.name);
    CHECK(loaded.equippedWeapon.affixPrefix == "Flamejante");
    CHECK(loaded.equippedWeapon.bonusVampirism == doctest::Approx(0.08f));
    CHECK(loaded.equippedWeapon.bonusCrit == doctest::Approx(0.12f));
    REQUIRE(loaded.inventory.size() == 1);
    CHECK(loaded.inventory[0].type == ItemType::MetalScrap);
    CHECK_FALSE(loaded.inventory[0].name.empty());
    CHECK(loadedMeta.ownedCosmetics.size() == 2);
    CHECK(loadedMeta.unlockedAchievements.size() == 2);
    CHECK(loadedMeta.tutorialSkipped);
    CHECK(loadedMeta.tutorialStep == 4);
    CHECK(loadedMeta.zonesVisitedSet == 0x1F);
    CHECK(loadedMeta.threatLevel == 4);
    CHECK(loadedMeta.worldSeed == 424242u);

    // Corrupt a line in the save file and verify load() fails WITHOUT mutating live player!
    {
        std::string content;
        {
            std::ifstream in("saves/darknet_slot0.txt", std::ios::binary);
            content.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        }
        auto pos = content.find("credits 1337");
        REQUIRE(pos != std::string::npos);
        content.replace(pos, 12, "credits 9999");
        std::ofstream out("saves/darknet_slot0.txt", std::ios::binary | std::ios::trunc);
        out << content;
    }

    Player sentinel;
    sentinel.level = 99;
    sentinel.credits = 42;
    sentinel.position = {555.0f, 666.0f};
    CHECK_FALSE(SaveManager::load(sentinel, loadedQs, z, 0, nullptr, nullptr, nullptr, &loadedMeta));
    CHECK(sentinel.level == 99);
    CHECK(sentinel.credits == 42);
    CHECK(sentinel.position.x == doctest::Approx(555.0f));
}

TEST_CASE("SaveManager - slot invalido nao cria arquivo estranho") {
    ScopedTempCwd tmp;
    SaveManager::deleteSave(-1);
    SaveManager::deleteSave(999);
    // Nao deve existir arquivo com slot -1 ou 999.
    CHECK_FALSE(SaveManager::hasSave(-1));
    CHECK_FALSE(SaveManager::hasSave(999));
}

// ── Projectile ───────────────────────────────────────────────────────────────

TEST_CASE("Projectile - move e atinge alcance maximo") {
    Projectile p({0, 0}, {1, 0}, 10.0f, 100.0f, 50.0f, RED, false);
    CHECK(p.active);
    CHECK(p.velocity.x == doctest::Approx(50.0f));
    CHECK(p.velocity.y == doctest::Approx(0.0f));

    p.update(1.0f);          // move 50 unidades
    CHECK(p.position.x == doctest::Approx(50.0f));
    CHECK_FALSE(p.isOutOfRange());

    p.update(1.0f);          // mais 50 = 100 = alcance maximo
    CHECK(p.position.x == doctest::Approx(100.0f));
    CHECK(p.isOutOfRange());
}

TEST_CASE("Projectile - direcao zero fica inativo") {
    Projectile p({0, 0}, {0, 0}, 10.0f, 100.0f, 50.0f, RED, false);
    CHECK_FALSE(p.active);
}

// ── Player: regras puras de stats ────────────────────────────────────────────

TEST_CASE("Player - applyClass define stats base distintos") {
    Player soldado;
    soldado.applyClass(CharacterClass::Soldado);
    CHECK(soldado.getCharClass() == CharacterClass::Soldado);
    float soldadoHP = soldado.maxHealth;

    Player mago;
    mago.applyClass(CharacterClass::Mago);
    CHECK(mago.maxHealth < soldadoHP);          // mago tem menos vida
    CHECK(mago.attackRange > soldado.attackRange); // mago tem mais alcance
}

TEST_CASE("Player - takeDamage respeita defesa e clampa em zero") {
    Player p;
    p.applyClass(CharacterClass::Soldado);
    float hp = p.health;
    p.defense = 10.0f;
    p.takeDamage(50.0f);   // reducao de 10% -> 45 de dano efetivo
    CHECK(p.health == doctest::Approx(hp - 45.0f));
    // i-frames block immediate follow-up hit within 0.18s
    p.takeDamage(9999.0f);
    CHECK(p.health == doctest::Approx(hp - 45.0f));

    p.update(0.25f);       // expire i-frames
    p.takeDamage(9999.0f); // overkill
    CHECK(p.health == doctest::Approx(0.0f));
    CHECK(p.health <= 0.0f);
}

TEST_CASE("Player - heal nao ultrapassa maxHealth") {
    Player p;
    p.applyClass(CharacterClass::Soldado);
    p.health = 10.0f;
    p.heal(500.0f);
    CHECK(p.health == doctest::Approx(p.maxHealth));
}

TEST_CASE("Player - addXP sobe de nivel") {
    Player p;
    p.applyClass(CharacterClass::Soldado);
    int startLevel = p.level;
    p.addXP(150);          // suficiente para subir pelo menos 1 nivel
    CHECK(p.level > startLevel);
}

TEST_CASE("Player - equipItem aplica stats") {
    Player p;
    p.applyClass(CharacterClass::Soldado);
    float baseDmg = p.attackDamage;
    p.equipItem(EDB::rifleEnergia());
    CHECK(p.equippedWeapon.id == EDB::rifleEnergia().id);
    CHECK(p.attackDamage > baseDmg);
}

TEST_CASE("Player - usePotion cura e ativa cooldown") {
    Player p;
    p.applyClass(CharacterClass::Soldado);
    p.health = 10.0f;
    p.usePotion();
    CHECK(p.health > 10.0f);
    CHECK_FALSE(p.potionReady());
}

TEST_CASE("Player - equipFromBag devolve item com slot invalido") {
    Player p;
    p.applyClass(CharacterClass::Soldado);
    Equipment bug = EDB::pistolaPlas();
    bug.slot = EquipSlot::None;   // simula item corrompido/invalido
    p.equipBag.push_back(bug);
    size_t before = p.equipBag.size();
    p.equipFromBag(0);
    CHECK(p.equipBag.size() == before);   // nao perdeu o item
}

// ── Tilemap ──────────────────────────────────────────────────────────────────

TEST_CASE("Tilemap - generate cria dimensoes corretas e paredes") {
    Tilemap tm;
    tm.generate(ZoneID::LARuins);
    CHECK(tm.width == 40);
    CHECK(tm.height == 40);
    REQUIRE(tm.tiles.size() == static_cast<size_t>(tm.height));
    REQUIRE(tm.tiles[0].size() == static_cast<size_t>(tm.width));

    int walls = 0;
    for (int y = 0; y < tm.height; ++y)
        for (int x = 0; x < tm.width; ++x)
            if (tm.isWall(x, y)) ++walls;
    CHECK(walls > 0);
}

TEST_CASE("Tilemap - isWallAtPosition dentro e fora dos limites") {
    Tilemap tm;
    tm.generate(ZoneID::LARuins);
    // Outer border tile (0,0) is always a wall in closed maps.
    CHECK(tm.isWallAtPosition({ tm.tileSize * 0.5f, tm.tileSize * 0.5f }));

    // Closed map: negative / out-of-bounds coords are walls.
    CHECK(tm.isWallAtPosition({ -1.0f, -1.0f }));
    CHECK(tm.isWallAtPosition({ -1000.0f, -1000.0f }));

    // Open world: outside grid bounds is free floor.
    Tilemap ow;
    ow.generateOpenWorld();
    CHECK_FALSE(ow.isWallAtPosition({ -1000.0f, -1000.0f }));
}

TEST_CASE("Tilemap - generateOpenWorld cria layout 3x3") {
    Tilemap tm;
    tm.generateOpenWorld();
    CHECK(tm.openWorld);
    CHECK(tm.width == Tilemap::OW_ZONE_W * Tilemap::OW_COLS);
    CHECK(tm.height == Tilemap::OW_ZONE_H * Tilemap::OW_ROWS);
}

// ── SkillTree ────────────────────────────────────────────────────────────────
// Guarda de regressao para o P0 "tier 3 inatingivel": a cadeia de requisitos e
// T1 livre -> T2 precisa 2 gastos no ramo -> T3 precisa 3 gastos no ramo,
// e cada ramo so tem 2x T1 + 1x T2 antes do seu T3.

TEST_CASE("SkillTree - tier gating: T1 livre, T2 exige 2 gastos, T3 exige 3") {
    using namespace SkillTree;
    uint32_t mask = 0;
    // Perks T1 do ramo Sight compraveis imediatamente; T2/T3 bloqueados.
    CHECK(canBuy(mask, 0));
    CHECK(canBuy(mask, 1));
    CHECK_FALSE(canBuy(mask, 2));
    CHECK_FALSE(canBuy(mask, 3));
    // Com apenas 1 gasto no ramo, T2 continua bloqueado.
    mask |= bit(0);
    CHECK_FALSE(canBuy(mask, 2));
    // Com 2 gastos (ambos T1), T2 abre; T3 ainda bloqueado.
    mask |= bit(1);
    CHECK(canBuy(mask, 2));
    CHECK_FALSE(canBuy(mask, 3));
    // Com o T2 comprado (3 gastos no ramo), T3 abre.
    mask |= bit(2);
    CHECK(canBuy(mask, 3));
    // Perks ja comprados nao podem ser recomprados.
    CHECK_FALSE(canBuy(mask, 0));
    CHECK_FALSE(canBuy(mask, 1));
    CHECK_FALSE(canBuy(mask, 2));
}

TEST_CASE("SkillTree - os 12 perks sao alcancaveis nos tres ramos") {
    using namespace SkillTree;
    uint32_t mask = 0;
    for (int b = 0; b < 3; ++b) {
        CHECK(canBuy(mask, b * 4 + 0));
        mask |= bit(b * 4 + 0);
        CHECK(canBuy(mask, b * 4 + 1));
        mask |= bit(b * 4 + 1);
        CHECK(canBuy(mask, b * 4 + 2));
        mask |= bit(b * 4 + 2);
        CHECK(canBuy(mask, b * 4 + 3));
        mask |= bit(b * 4 + 3);
    }
    // Arvore totalmente saturada: nada mais para comprar.
    for (int i = 0; i < PERK_COUNT; ++i)
        CHECK_FALSE(canBuy(mask, i));
}

// ── Quest (regras puras de progresso) ────────────────────────────────────────

TEST_CASE("Quest - progresso clampa no alvo e completa") {
    Quest q("q1", "Titulo", "Desc", "npc", QuestType::Kill, 3);
    CHECK(q.active);
    CHECK_FALSE(q.isComplete());
    q.updateProgress(1);
    CHECK(q.current == 1);
    CHECK_FALSE(q.isComplete());
    q.updateProgress(10);   // estoura o alvo
    CHECK(q.current == 3);  // clampa no target
    CHECK(q.isComplete());
    q.updateProgress(5);    // completa: nao acumula mais
    CHECK(q.current == 3);
}

TEST_CASE("Quest - inativa nao acumula e texto de progresso correto") {
    Quest q("q1", "Titulo", "Desc", "npc", QuestType::Collect, 2);
    q.active = false;
    q.updateProgress(1);    // inativa: ignora
    CHECK(q.current == 0);
    q.active = true;
    q.updateProgress(2);
    CHECK(q.isComplete());
    CHECK(q.getProgressText() == "2/2");
}

// ── Economia de itens e tabela de loot ───────────────────────────────────────

TEST_CASE("Item - drops especiais tem raridade e valor consistentes") {
    Vector2 p = {10.0f, 20.0f};

    Item cred = Item::createCredits(p, 500);
    CHECK(cred.type == ItemType::Credits);
    CHECK(cred.value == 500);
    CHECK(cred.position.x == doctest::Approx(p.x));

    Item tech = Item::createTech(p);
    CHECK(tech.rarity == ItemRarity::Rare);
    CHECK(tech.value == 80);

    Item elite = Item::createEliteDrop(p);
    CHECK(elite.type == ItemType::NanoCore);
    CHECK(elite.rarity == ItemRarity::Epic);
    CHECK(elite.value == 200);
}

TEST_CASE("Item - createRandom respeita a tabela de loot") {
    SetRandomSeed(42);
    int common = 0, uncommon = 0;
    for (int i = 0; i < 600; ++i) {
        Item it = Item::createRandom({0, 0});
        CHECK(it.value > 0);
        bool validType = it.type == ItemType::ScrapMetal || it.type == ItemType::HealthPack ||
                         it.type == ItemType::WeaponPart || it.type == ItemType::EnergyCore ||
                         it.type == ItemType::PlasmaCell;
        CHECK(validType);
        if (it.rarity == ItemRarity::Common) ++common;
        else if (it.rarity == ItemRarity::Uncommon) ++uncommon;
        else CHECK(false);  // raridade fora da tabela de drops basicos
    }
    // Tabela: 3/6 common vs 3/6 uncommon — margem larga contra flutiacao
    CHECK(common >= 200);
    CHECK(uncommon >= 200);
}

// ── Matematica de combate ────────────────────────────────────────────────────

TEST_CASE("SkillTree - statsFor aplica os multiplicadores dos perks") {
    using namespace SkillTree;
    PerkStats base = statsFor(0);
    CHECK(base.weaponMult == doctest::Approx(1.0f));
    CHECK(base.skillMult == doctest::Approx(1.0f));
    CHECK(base.cdMult == doctest::Approx(1.0f));
    CHECK(base.evade == doctest::Approx(0.0f));
    CHECK(base.lifesteal == doctest::Approx(0.0f));
    CHECK(base.revive == false);

    CHECK(statsFor(bit(0)).weaponMult == doctest::Approx(1.10f));

    // perks 0 + 3 acumulam multiplicativamente: 1.10 * 1.20 = 1.32
    PerkStats p03 = statsFor(bit(0) | bit(3));
    CHECK(p03.weaponMult == doctest::Approx(1.32f));
    CHECK(p03.skillMult == doctest::Approx(1.20f));
    CHECK(p03.burstProj == 2);

    PerkStats p7 = statsFor(bit(7));   // Fantasma Digital
    CHECK(p7.evade == doctest::Approx(0.12f));
    CHECK(p7.overloadBonus == doctest::Approx(3.0f));

    CHECK(statsFor(bit(10)).lifesteal == doctest::Approx(0.15f));  // Hack of Blood
    CHECK(statsFor(bit(11)).revive == true);                       // Protocolo Imortal
}

TEST_CASE("Player - dano efetivo combina sobrecarga e multiplicador de arma") {
    Player p;
    p.applyClass(CharacterClass::Soldado);
    p.attackDamage = 100.0f;

    // sem sobrecarga, sem perks: dano plano
    CHECK(p.getEffectiveDamage() == doctest::Approx(100.0f));

    // perk 0 (+10% de dano de arma)
    p.perkMask = SkillTree::bit(0);
    CHECK(p.getEffectiveDamage() == doctest::Approx(110.0f));
}

// ── BotController: desvio de telegraph (DANGER ZONE) ─────────────────────────

TEST_CASE("BotController - dodge tem prioridade maxima e move para fora da zona") {
    BotController bot;
    bot.active = true;
    Vector2 playerPos = {100.0f, 100.0f};
    bool skills[6] = {false, false, false, false, false, false};
    std::vector<Vector2> none;

    // Circulo de perigo cobrindo o jogador
    BotController::DangerZone z;
    z.origin = playerPos;
    z.shape  = 0;
    z.range  = 150.0f;
    bot.dangerZones.push_back(z);

    Vector2 esc = {0, 0};
    REQUIRE(bot.findDangerEscape(playerPos, esc));
    CHECK(Vector2Distance(playerPos, esc) > 200.0f);   // ponto de fuga distante

    auto dec = bot.update(0.016f, playerPos, 200.0f, 100.0f, 100.0f,
                          1, 0, 60.0f, none, none, skills, none, 0);
    CHECK(dec.shouldMove);
    CHECK(Vector2Distance(dec.moveTarget, playerPos) > 150.0f);

    // Fora de qualquer zona: nenhuma fuga
    CHECK_FALSE(bot.findDangerEscape({4000.0f, 4000.0f}, esc));
}

TEST_CASE("BotController - findDangerEscape respeita shapes de setor e retangulo") {
    BotController bot;
    BotController::DangerZone sector;
    sector.origin = {0, 0};
    sector.dir    = {1, 0};
    sector.shape  = 1;
    sector.range  = 300.0f;
    sector.arc    = 0.4f;
    bot.dangerZones.push_back(sector);
    Vector2 esc = {0, 0};
    CHECK(bot.findDangerEscape({200.0f, 20.0f}, esc));       // dentro do setor
    CHECK_FALSE(bot.findDangerEscape({200.0f, 200.0f}, esc)); // fora do arco
    CHECK_FALSE(bot.findDangerEscape({500.0f, 0.0f}, esc));   // fora do alcance

    BotController bot2;
    BotController::DangerZone rect;
    rect.origin = {0, 0};
    rect.dir    = {1, 0};
    rect.shape  = 2;
    rect.range  = 300.0f;
    rect.width  = 100.0f;
    bot2.dangerZones.push_back(rect);
    CHECK(bot2.findDangerEscape({150.0f, 20.0f}, esc));       // inside forward rect
    CHECK_FALSE(bot2.findDangerEscape({150.0f, 200.0f}, esc)); // outside width
    CHECK(bot2.findDangerEscape({280.0f, 0.0f}, esc));         // near front end (0..range)
    CHECK_FALSE(bot2.findDangerEscape({-80.0f, 0.0f}, esc));   // behind origin (forward-offset)
    CHECK_FALSE(bot2.findDangerEscape({340.0f, 0.0f}, esc));   // beyond range
}

// ── New Wave 4 Behavioral Tests ──────────────────────────────────────────────

TEST_CASE("InputMap - int alt binding persistence, distinct strings, malformed load safety") {
    ScopedTempCwd tmp;
    InputMap im;
    im.bind(Action::Interact, KEY_F, false);
    im.bind(Action::Interact, KEY_G, true);
    CHECK(im.getBindingString(Action::Interact) == "F / G");
    CHECK(im.getBindingString(Action::MoveUp) != im.getBindingString(Action::MoveDown));

    REQUIRE(im.save("saves/test_controls.cfg"));
    InputMap loaded;
    REQUIRE(loaded.load("saves/test_controls.cfg"));
    CHECK(loaded.getBindingString(Action::Interact) == "F / G");

    // Malformed values must not throw or crash.
    std::unordered_map<std::string, std::string> bad = {
        {"Interact_primary", "not_a_number"},
        {"Interact_alt", "99999999999999999999"}
    };
    CHECK_NOTHROW(loaded.load(bad));
}

TEST_CASE("Enemy & EnemyProjectile - melee cooldown, single shootCooldown tick, Tier-3 speed, range/zero-dir") {
    // Melee attackCooldown enforced for Zombie, Ghost, OmegaBoss.
    for (EnemyType t : { EnemyType::Zombie, EnemyType::Ghost, EnemyType::OmegaBoss }) {
        Enemy e({0, 0}, t);
        float d1 = e.attackIfReady(0.016f, {1.0f, 0.0f});
        CHECK(d1 > 0.0f);
        float d2 = e.attackIfReady(0.016f, {1.0f, 0.0f});
        CHECK(d2 == doctest::Approx(0.0f));
    }

    // Single shootCooldown decrement per update tick.
    Enemy shooter({0, 0}, EnemyType::Shooter);
    shooter.shootCooldown = 2.0f;
    shooter.update(0.5f, {500.0f, 0.0f});
    CHECK(shooter.shootCooldown == doctest::Approx(1.5f).epsilon(0.05));

    // Tier-3 enemy evolves at aliveTimer >= 150s (T1@30s, T2@75s, T3@150s) with faster shootRate.
    Enemy s1({0, 0}, EnemyType::Shooter);
    float initialRate = s1.shootRate;
    s1.update(31.0f, {500.0f, 0.0f});  // Tier 1
    s1.update(45.0f, {500.0f, 0.0f});  // Tier 2 (76s)
    s1.update(75.0f, {500.0f, 0.0f});  // Tier 3 (151s)
    CHECK(s1.evolTier == 3);
    CHECK(s1.shootRate < initialRate);

    // EnemyProjectile custom maxRng > 380 and zero direction inactive.
    EnemyProjectile longShot({0, 0}, {1, 0}, 10.0f, 100.0f, RED, 600.0f);
    CHECK(longShot.active);
    longShot.update(4.5f); // 450px > old 380px hardcoded cap
    CHECK_FALSE(longShot.isOutOfRange());
    longShot.update(2.0f); // 650px > 600px
    CHECK(longShot.isOutOfRange());

    EnemyProjectile zeroDir({0, 0}, {0, 0}, 10.0f, 100.0f, RED, 600.0f);
    CHECK_FALSE(zeroDir.active);
}

TEST_CASE("AnomalySystem - consumeWaveCompleted fires once when wave clears") {
    AnomalySystem as;
    as.waveActive = true;
    AnomalyPortal p;
    p.setup({100, 100}, 1);
    p.state = PortalState::Closed;
    as.portals.push_back(p);

    as.update(0.016f, {0, 0});
    CHECK(as.consumeWaveCompleted());
    CHECK_FALSE(as.consumeWaveCompleted()); // consumed!
}

TEST_CASE("BuildingSystem - healReady single-heal latch and level clamp on load") {
    BuildingSystem bs;
    Building med({0, 0}, BuildingType::MedBay);
    med.built = true;
    med.active = true;
    med.healTimer = 0.0f;
    med.healRate = 2.0f;
    bs.buildings.push_back(med);

    std::vector<Enemy*> noEnemies;
    bs.update(2.1f, {10, 0}, nullptr, noEnemies); // arms healReady
    float hp = 50.0f;
    bs.healPlayerIfNear({10, 0}, hp, 200.0f);
    CHECK(hp > 50.0f);
    float afterFirst = hp;
    bs.healPlayerIfNear({10, 0}, hp, 200.0f);
    CHECK(hp == doctest::Approx(afterFirst)); // latched: no double heal

    // Building level clamp [1,3] when loading out-of-range level using real BDG_V1 format.
    std::vector<std::string> saveLines = {
        "BDG_V1",
        "buildingCount 2",
        "bld 100.0 200.0 0 500.0 500.0 9 1 1.0 0.0 0 0.0 0.0 0.0 0.0 0.0",
        "bld 300.0 400.0 1 200.0 200.0 -5 1 1.0 0.0 0 0.0 0.0 0.0 0.0 0.0"
    };
    REQUIRE(bs.load(saveLines));
    REQUIRE(bs.buildings.size() == 2);
    CHECK(bs.buildings[0].level == 3);
    CHECK(bs.buildings[1].level == 1);
}

TEST_CASE("Player - crafting materials not consumed, Protocolo Imortal exact 0 HP, tryFuseItems updates cdFusionMult") {
    Player p;
    p.applyClass(CharacterClass::Soldado);
    Item metal{}; metal.initFromType(ItemType::MetalScrap);
    Item cara{};  cara.initFromType(ItemType::AlienCarapace);
    p.inventory.push_back(metal);
    p.inventory.push_back(cara);
    CHECK_FALSE(p.useInventoryItem(0));
    CHECK_FALSE(p.useInventoryItem(1));
    CHECK(p.inventory.size() == 2);

    // Protocolo Imortal (perk 11) must trigger when health reaches exact 0.0f.
    p.perkMask = SkillTree::bit(11);
    p.reviveReady = true;
    p.health = 20.0f;
    p.defense = 0.0f;
    p.takeDamage(20.0f); // exact 0.0f before revive
    CHECK_FALSE(p.reviveReady);
    CHECK(p.health > 0.0f);

    // tryFuseItems with 3 PlasmaCells lowers cdFusionMult and updates skill cooldown immediately.
    Player p2;
    p2.applyClass(CharacterClass::Soldado);
    float oldCd = p2.skills[0].cooldown;
    for (int i = 0; i < 3; ++i) {
        Item cell{}; cell.initFromType(ItemType::PlasmaCell);
        p2.inventory.push_back(cell);
    }
    REQUIRE(p2.tryFuseItems());
    CHECK(p2.cdFusionMult < 1.0f);
    CHECK(p2.skills[0].cooldown < oldCd);
}

TEST_CASE("InfernoZone - seed 0 guard and bounds safety") {
    InfernoZoneSystem iz;
    iz.generate(1200, 1200, 0u);
    CHECK(iz.active);
    CHECK_NOTHROW(iz.update(0.1f, {600.0f, 600.0f}, false));

    InfernoZoneSystem izOW;
    izOW.generateOpenWorld({12288.0f, 12288.0f}, 7540.0f, 1050.0f, 0u);
    CHECK(izOW.active);
    // Safe-zone center must never be in lava.
    CHECK_FALSE(izOW.isInLava({12288.0f, 12288.0f}));
}

TEST_CASE("EnemyDirector - dmgAccum window reset and spawnWeight adaptation") {
    EnemyDirector dir;
    // Simulate a kiting player scoring kills with low damage taken (pressure < 0.25).
    for (int i = 0; i < 3; ++i) {
        dir.observe(0.1f, {0, 0}, 100.0f, 100.0f, i * 3, 5);
        dir.observe(6.1f, {2500.0f, 0}, 99.0f, 100.0f, i * 3 + 3, 5);
    }
    CHECK(dir.profile().adaptLevel > 0);
    CHECK(dir.profile().damageTaken >= 0.0f);
    CHECK(dir.spawnWeight(true, false, false) > dir.spawnWeight(false, true, false));
}

// ── Evolution Wave Tests (i18n, Dash, EMP Shock, Reroll, WorldEvent, Audio) ──

TEST_CASE("Loc - loads PT/EN catalogs, switches language, falls back, loads 5 story acts") {
    std::string contentDir = std::filesystem::exists("content/lang_pt.txt") ? "content" : "../../content";
    REQUIRE(Loc::load("pt", contentDir));
    CHECK(Loc::currentLang() == "pt");
    CHECK(std::string(Loc::tr("settings.title")) != "settings.title");
    CHECK(std::string(Loc::tr("missing.key.xyz", "FALLBACK_OK")) == "FALLBACK_OK");

    REQUIRE(Loc::load("en", contentDir));
    CHECK(Loc::currentLang() == "en");
    CHECK(std::string(Loc::tr("hud.dash")) != "");

    // Restore PT default after test
    REQUIRE(Loc::load("pt", contentDir));

    auto acts = Loc::loadStoryActs(contentDir + "/story_acts.txt");
    CHECK(acts.size() == 5);
}

TEST_CASE("Player::triggerDash - cooldown, i-frames, ghosts, and Perfect Dodge buff") {
    Player p;
    p.applyClass(CharacterClass::Soldado);
    REQUIRE(p.triggerDash({1.0f, 0.0f}, true));
    CHECK(p.dashTimer > 0.0f);
    CHECK(p.dashCooldown > 0.0f);
    CHECK(p.iFramesTimer >= 0.28f);
    CHECK_FALSE(p.dashGhosts.empty());
    CHECK(p.getCritChance() == doctest::Approx(1.0f));
    CHECK_FALSE(p.triggerDash({0.0f, 1.0f}, false)); // blocked by active dash / cooldown

    CHECK(p.consumePerfectDodgeBuff());
    CHECK_FALSE(p.consumePerfectDodgeBuff());
    p.update(0.25f);
    CHECK(p.dashTimer == doctest::Approx(0.0f));
}

TEST_CASE("Enemy::empShockTimer decays during update") {
    Enemy e({0, 0}, EnemyType::Scout);
    e.empShockTimer = 3.0f;
    e.update(0.5f, {400.0f, 0.0f});
    CHECK(e.empShockTimer == doctest::Approx(2.5f).epsilon(0.05));
    e.update(5.0f, {400.0f, 0.0f});
    CHECK(e.empShockTimer == doctest::Approx(0.0f));
}

TEST_CASE("CraftingSystem::rerollEquipment - deducts credits, sets affixes, guards empty/broke") {
    Equipment empty;
    int credits = 1000;
    CHECK_FALSE(CraftingSystem::rerollEquipment(empty, credits));
    CHECK(credits == 1000);

    Equipment w = EDB::rifleEnergia();
    w.tier = 2;
    int broke = 10;
    CHECK_FALSE(CraftingSystem::rerollEquipment(w, broke));
    CHECK(broke == 10);

    int cost = CraftingSystem::rerollCost(w);
    REQUIRE(cost == 300);
    credits = 500;
    REQUIRE(CraftingSystem::rerollEquipment(w, credits));
    CHECK(credits == 200);
    CHECK(w.affixCount == 2);
    CHECK_FALSE(w.affixPrefix.empty());
    CHECK_FALSE(w.affixSuffix.empty());
}

TEST_CASE("WorldEventManager - HackTerminal completion and EliteBounty kill reward") {
    WorldEventManager mgr;
    mgr.spawnEvent(WorldEventType::HackTerminal, {2000.0f, 2000.0f}, 0);
    REQUIRE(mgr.current.active);

    int cr = 0, xp = 0; bool drop = false, wave = false;
    Vector2 dpos{0, 0}, wpos{0, 0};
    mgr.update(1.0f, {2000.0f, 2000.0f}, false, cr, xp, drop, dpos, wave, wpos);
    CHECK(wave);
    mgr.update(25.0f, {2000.0f, 2000.0f}, false, cr, xp, drop, dpos, wave, wpos);
    CHECK(mgr.current.completed);
    CHECK(cr > 0);
    CHECK(xp > 0);
    CHECK(drop);

    mgr.spawnEvent(WorldEventType::EliteBounty, {3000.0f, 3000.0f}, 1);
    CHECK(mgr.notifyTargetEnemyKilled({3000.0f, 3000.0f}));
    cr = 0; xp = 0; drop = false; wave = false;
    mgr.update(0.1f, {3000.0f, 3000.0f}, false, cr, xp, drop, dpos, wave, wpos);
    CHECK(cr > 0);
    CHECK(xp > 0);
}

TEST_CASE("AudioManager - volume sliders clamp safely without audio device") {
    AudioManager am;
    CHECK(am.sfxExplosionBig.stream.buffer == nullptr);
    am.setMasterVolume(2.5f);
    CHECK(am.masterVolume == doctest::Approx(1.0f));
    am.setMusicVolume(-0.4f);
    CHECK(am.musicVolume == doctest::Approx(0.0f));
    am.setSfxVolume(0.45f);
    CHECK(am.sfxVolume == doctest::Approx(0.45f));
    am.setVoiceVolume(0.8f);
    CHECK(am.voiceVolume == doctest::Approx(0.8f));
    // Uninitialized audio calls must be safe no-ops in headless mode.
    am.playDistantExplosion();
    am.playFootstep();
    am.playHit();
    am.playDeathCry();
    am.updateAmbient(1.0f, 0);
}

TEST_CASE("InputMap - Action::Dash default, rebind, and resetDefaults") {
    InputMap im;
    CHECK(im.getPrimary(Action::Dash) == KEY_LEFT_CONTROL);
    CHECK(im.getAlt(Action::Dash) == KEY_V);
    im.bind(Action::Dash, KEY_C, false);
    CHECK(im.getPrimary(Action::Dash) == KEY_C);
    im.resetDefaults();
    CHECK(im.getPrimary(Action::Dash) == KEY_LEFT_CONTROL);
    CHECK(im.getAlt(Action::Dash) == KEY_V);
}

TEST_CASE("Equipment - powerScore and salvageValue") {
    Equipment empty;
    CHECK(empty.powerScore() == doctest::Approx(0.0f));
    CHECK(empty.salvageValue() == 0);

    Equipment w = EDB::rifleEnergia();
    float baseScore = w.powerScore();
    CHECK(baseScore > 50.0f);
    CHECK(w.salvageValue() == w.tier * 35);

    w.upgradeLevel = 2;
    w.affixCount = 2;
    w.bonusDamage = 12.0f;
    CHECK(w.powerScore() > baseScore);
    CHECK(w.salvageValue() == w.tier * 35 + 2 * 50 + 2 * 25);
}

TEST_CASE("Enemy - Elite modifiers 0..5, Teleporter blink, and Boss 3-phase transitions") {
    Enemy e({0.0f, 0.0f}, EnemyType::Scout);
    e.makeElite(4);
    CHECK(std::string(e.eliteModName()) == "VAMPIRICO");
    e.makeElite(5);
    CHECK(std::string(e.eliteModName()) == "TELEPORTE");
    e.eliteTeleportCD = 0.01f;
    e.update(0.1f, {300.0f, 0.0f});
    CHECK(e.justTeleported);

    Enemy boss({0.0f, 0.0f}, EnemyType::Boss);
    boss.bossPhase = 1;
    boss.health = boss.maxHealth * 0.65f;
    boss.update(0.05f, {400.0f, 0.0f});
    CHECK(boss.bossPhase == 2);
    CHECK(boss.justPhaseChanged);
    CHECK(boss.bossInvulnTimer > 0.0f);

    float preHp = boss.health;
    boss.takeDamage(100.0f);
    float takenPhaseShield = preHp - boss.health;
    CHECK(takenPhaseShield < 30.0f);

    boss.bossInvulnTimer = 0.0f;
    boss.justPhaseChanged = false;
    boss.health = boss.maxHealth * 0.30f;
    boss.update(0.05f, {400.0f, 0.0f});
    CHECK(boss.bossPhase == 3);
    CHECK(boss.justPhaseChanged);
}

TEST_CASE("EndgameManager - daily seed, waves, mutators, score, and atomic leaderboard") {
    CHECK(EndgameManager::computeDailySeed(2026, 12, 20) == EndgameManager::computeDailySeed(2026, 12, 20));
    CHECK(EndgameManager::computeDailySeed(2026, 12, 20) != EndgameManager::computeDailySeed(2026, 12, 21));

    EndgameManager em;
    em.start(EndgameType::EndlessArena, 42);
    REQUIRE(em.isActive());
    int cnt = 0; bool spawnBoss = false;
    CHECK_FALSE(em.update(0.1f, 0, cnt, spawnBoss));
    CHECK(em.update(1.0f, 0, cnt, spawnBoss));
    CHECK(em.currentWave() == 1);
    CHECK(cnt == 6);
    CHECK_FALSE(spawnBoss);

    em.recordKill(false);
    em.recordKill(true);
    CHECK(em.computeScore() == 100 + 25 + 425);

    const std::string tmpLb = "test_leaderboard_tmp.txt";
    std::remove(tmpLb.c_str());
    for (int i = 1; i <= 12; ++i) {
        LeaderboardEntry le;
        le.date = "2026-12-20";
        le.seed = 42;
        le.mode = 1;
        le.wave = i;
        le.kills = i * 5;
        le.score = i * 100;
        le.charClass = 0;
        EndgameManager::recordLeaderboardRun(tmpLb, le);
    }
    auto top = EndgameManager::loadLeaderboard(tmpLb);
    std::remove(tmpLb.c_str());
    REQUIRE(top.size() == 10);
    CHECK(top.front().score == 1200);
    CHECK(top.back().score == 300);
}

TEST_CASE("AudioManager - crossfade and combatMix safe without audio device") {
    AudioManager am;
    am.setZone(ZoneID::Bunker);
    am.setCombat(true);
    am.updateMusic(0.5f);
    am.updateMusic();
    CHECK(am.combatMix == doctest::Approx(0.0f));
    CHECK(am.crossfadeFromIdx == -1);
}

TEST_CASE("SteamIntegration - offline fallbacks are safe") {
    CHECK_FALSE(SteamIntegration::isAvailable());
    CHECK_FALSE(SteamIntegration::overlayActive());
    CHECK_FALSE(SteamIntegration::cloudWrite("test.sav", "abc"));
    std::string out;
    CHECK_FALSE(SteamIntegration::cloudRead("test.sav", out));
    SteamIntegration::setRichPresence("status", "Testing");
    CHECK_FALSE(SteamIntegration::playerName().empty());
}

TEST_CASE("InputMap - Action::WorldMap default and rebind") {
    InputMap im;
    CHECK(im.getPrimary(Action::WorldMap) == KEY_M);
    CHECK(im.getAlt(Action::WorldMap) == 0);
    im.bind(Action::WorldMap, KEY_N, false);
    CHECK(im.getPrimary(Action::WorldMap) == KEY_N);
    im.resetDefaults();
    CHECK(im.getPrimary(Action::WorldMap) == KEY_M);
}

TEST_CASE("CrashLog - formatReport produces deterministic diagnostic text") {
    std::string rep = CrashLog::formatReport("SIGSEGV", 11, "Ruinas de LA", 2, 20260821);
    CHECK(rep.find("KRONOSFALL") != std::string::npos);
    CHECK(rep.find("SIGSEGV") != std::string::npos);
    CHECK(rep.find("Ruinas de LA") != std::string::npos);
    CHECK(rep.find("20260821") != std::string::npos);
}

TEST_CASE("Equipment - Set bonuses (2pc/3pc Nexus, Abyssal, Inferno), sockets, and lock") {
    Equipment w = EDB::rifleEnergia();
    Equipment a = EDB::armaduraAvan();
    Equipment imp;
    auto b2 = Equipment::computeSetBonus(w, a, imp);
    CHECK(b2.nexusCount == 2);
    CHECK(b2.dmgMult == doctest::Approx(1.10f));
    CHECK(b2.hpBonus == doctest::Approx(40.0f));
    CHECK(b2.activeSummary.find("NEXUS (2/3)") != std::string::npos);

    imp = EDB::neuralLink();
    auto b3 = Equipment::computeSetBonus(w, a, imp);
    CHECK(b3.nexusCount == 3);
    CHECK(b3.dmgMult == doctest::Approx(1.22f));
    CHECK(b3.defBonus == doctest::Approx(8.0f));

    w.socketMod = WeaponSocket::Piercing;
    CHECK(std::string(Equipment::socketName(w.socketMod)) == "PERFURANTE");
    w.locked = true;
    CHECK(w.locked);
}

TEST_CASE("Player - Loadout swap and set bonus application") {
    Player p;
    p.applyClass(CharacterClass::Soldado);
    p.equippedWeapon = EDB::railgunSkynet();
    p.equippedArmor  = EDB::exoesqueleto();
    p.applyEquipmentStats();
    float dmgAbyssal = p.getEffectiveDamage();
    CHECK(p.activeSetBonus.abyssalCount == 2);

    p.swapLoadout();
    CHECK(p.activeLoadout == 1);
    CHECK(p.equippedWeapon.isEmpty());
    CHECK(p.getEffectiveDamage() < dmgAbyssal);

    p.swapLoadout();
    CHECK(p.activeLoadout == 0);
    CHECK(p.equippedWeapon.id == "railgun_skynet");
    CHECK(p.getEffectiveDamage() == doctest::Approx(dmgAbyssal));
}

TEST_CASE("CodexSystem - 52 enemy types, tracking, and atomic save/load") {
    CodexSystem cx;
    CHECK(CodexSystem::totalTypes() == 52);
    cx.recordEncounter(0);
    cx.recordKill(0);
    cx.recordKill(51); // Archon
    CHECK(cx.discoveredCount() == 2);
    CHECK(cx.killsFor(0) == 1);
    CHECK(cx.killsFor(51) == 1);
    CHECK(std::string(CodexSystem::entryInfo(51).name).size() > 0);

    const std::string path = "test_codex_tmp.txt";
    std::remove(path.c_str());
    REQUIRE(cx.save(path));
    CodexSystem loaded;
    REQUIRE(loaded.load(path));
    std::remove(path.c_str());
    CHECK(loaded.discoveredCount() == 2);
    CHECK(loaded.killsFor(51) == 1);
}

TEST_CASE("ContentModConfig - base file loading and safe clamping") {
    ContentModConfig cfg;
    CHECK(cfg.enemyHpScale == doctest::Approx(1.0f));
    const std::string path = "test_mod_tmp.txt";
    {
        FILE* f = std::fopen(path.c_str(), "wb");
        REQUIRE(f != nullptr);
        std::fputs("# comment\nenemyHpScale = 99.0\nbarrelDamage = 250.0\nsocketRerollCost = 5\n", f);
        std::fclose(f);
    }
    REQUIRE(cfg.loadFile(path));
    std::remove(path.c_str());
    CHECK(cfg.enemyHpScale == doctest::Approx(5.0f));     // clamped
    CHECK(cfg.barrelDamage == doctest::Approx(250.0f));
    CHECK(cfg.socketRerollCost == 10);                    // clamped min
}

TEST_CASE("DestructibleManager - barrel blast and crate drop triggers") {
    DestructibleManager dm;
    dm.props.push_back({ {100.0f, 0.0f}, PropKind::ExplosiveBarrel, 20.0f, 20.0f, 18.0f, false, 0.0f });
    dm.props.push_back({ {200.0f, 0.0f}, PropKind::SupplyCrate,     20.0f, 20.0f, 18.0f, false, 0.0f });
    std::vector<Vector2> blasts, drops;
    CHECK(dm.damageAt({100.0f, 0.0f}, 10.0f, 50.0f, blasts, drops));
    CHECK(blasts.size() == 1);
    CHECK(drops.empty());
    CHECK(dm.damageAt({200.0f, 0.0f}, 10.0f, 50.0f, blasts, drops));
    CHECK(drops.size() == 1);
}

TEST_CASE("Companion - TacticalStance names and Hold anchor") {
    CHECK(std::string(Companion::stanceName(TacticalStance::Follow)) == "SEGUIR");
    CHECK(std::string(Companion::stanceName(TacticalStance::Hold)) == "DEFENDER");
    CHECK(std::string(Companion::stanceName(TacticalStance::Aggressive)) == "AGRESSIVO");
    Companion c(CompanionType::MarcoVeil);
    c.stance = TacticalStance::Hold;
    c.holdAnchor = { 500.0f, 500.0f };
    c.position = { 520.0f, 500.0f };
    std::vector<Enemy*> none;
    c.update(0.1f, { 1200.0f, 1200.0f }, none);
    CHECK(Vector2Distance(c.position, c.holdAnchor) < 200.0f);
}

TEST_CASE("AudioManager - spatial audio helpers are safe without audio device") {
    AudioManager am;
    am.setListenerPosition({100.0f, 100.0f});
    am.playExplosionAt({250.0f, 100.0f}, true);
    am.playExplosionAt({250.0f, 100.0f}, false);
    am.playHitAt({200.0f, 100.0f});
    CHECK(am.listenerPos.x == doctest::Approx(100.0f));
}

TEST_CASE("InputMap - Wave 7-9 actions and dynamic prompts") {
    InputMap im;
    CHECK(im.getPrimary(Action::Codex) == KEY_N);
    CHECK(im.getPrimary(Action::LoadoutSwap) == KEY_F1);
    CHECK(im.getPrimary(Action::CompanionStance) == KEY_T);
    im.lastInputWasGamepad = false;
    std::string kbPrompt = im.promptFor(Action::Codex);
    im.lastInputWasGamepad = true;
    std::string gpPrompt = im.promptFor(Action::Codex);
    CHECK_FALSE(kbPrompt.empty());
    CHECK_FALSE(gpPrompt.empty());
}
