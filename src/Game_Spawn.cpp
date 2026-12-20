// Game_Spawn.cpp — spawn de inimigos, bosses finais e companheiros; tela de vitoria.
// Extraido de Game.cpp. Mesma classe Game.
#include "Game.h"
#include "SpriteGen.h"
#include "SpriteExtrude.h"
#include <raylib.h>
#include <raymath.h>
#include "rlgl.h"
#include <cmath>
#include <algorithm>
#include <sstream>
#include <unordered_map>
#include <chrono>
#include <thread>
#include <string>

// ─── Spawn ───────────────────────────────────────────────────────────────────

void Game::spawnEnemy() {
    float angle = GetRandomValue(0, 360) * DEG2RAD;
    float dist  = (float)GetRandomValue(840, 1120);   // LONGE (fora da tela) — não "nascem do meu lado"
    Vector2 pos = {
        player.position.x + std::cos(angle) * dist,
        player.position.y + std::sin(angle) * dist
    };
    // Nunca dentro da ZONA SEGURA (cidade/refúgio): joga o spawn pra fora do raio.
    if (inSafeZone(pos)) {
        Vector2 d = { pos.x - safeZoneCenter.x, pos.y - safeZoneCenter.y };
        float l = std::sqrt(d.x*d.x + d.y*d.y); if (l < 1.0f) { d = {1.0f, 0.0f}; l = 1.0f; }
        pos.x = safeZoneCenter.x + d.x / l * (safeZoneRadius + 140.0f);
        pos.y = safeZoneCenter.y + d.y / l * (safeZoneRadius + 140.0f);
    }

    // Se o ponto continuar solido depois das tentativas, o inimigo nascia DENTRO
    // de um predio e ficava presos la para sempre: com a cidade densa isso zerou
    // o combate (0 abates em 80s com 30 inimigos vivos).
    auto slideToFree = [&](Vector2 q) {
        for (int st = 0; st < 14 && isBlocked(q); ++st) {
            Vector2 d = { player.position.x - q.x, player.position.y - q.y };
            float l = sqrtf(d.x*d.x + d.y*d.y); if (l < 1.0f) break;
            q.x += d.x / l * 70.0f; q.y += d.y / l * 70.0f;
        }
        return q;
    };
    int attempts = 0;
    while (tilemap.isWallAtPosition(pos) && attempts < 10) {
        angle = GetRandomValue(0, 360) * DEG2RAD;
        pos.x = player.position.x + std::cos(angle) * dist;
        pos.y = player.position.y + std::sin(angle) * dist;
        if (inSafeZone(pos)) {
            Vector2 d = { pos.x - safeZoneCenter.x, pos.y - safeZoneCenter.y };
            float l = std::sqrt(d.x*d.x + d.y*d.y); if (l < 1.0f) { d = {1.0f, 0.0f}; l = 1.0f; }
            pos.x = safeZoneCenter.x + d.x / l * (safeZoneRadius + 140.0f);
            pos.y = safeZoneCenter.y + d.y / l * (safeZoneRadius + 140.0f);
        }
        attempts++;
    }

    clampInsideOpenWorldBounds(pos, 120.0f);

    pos = slideToFree(pos);

    ZoneInfo info = getZoneInfo(currentZone);
    auto pickForRoll = [&](int roll) -> EnemyType {
        switch (currentZone) {
            case ZoneID::LARuins:
                if      (roll > 97) return EnemyType::OrcCibernetico;
                else if (roll > 95) return EnemyType::Zergling;
                else if (roll > 90) return EnemyType::Kamikaze;
                else if (roll > 78) return EnemyType::Shooter;
                else if (roll > 65) return EnemyType::Tank;
                else if (roll > 55) return EnemyType::Sniper;
                else                return EnemyType::Scout;
            case ZoneID::Bunker:
                if      (roll > 97) return EnemyType::PaladinCorrompido;
                else if (roll > 94) return EnemyType::OrcCibernetico;
                else if (roll > 91) return EnemyType::Hydra;
                else if (roll > 82) return EnemyType::Zergling;
                else if (roll > 77) return EnemyType::HunterDrone;
                else if (roll > 65) return EnemyType::Sniper;
                else if (roll > 51) return EnemyType::Shooter;
                else if (roll > 41) return EnemyType::Kamikaze;
                else                return EnemyType::Scout;
            case ZoneID::KronosForge:
                if      (roll > 95) return EnemyType::UndeadEnforcer;
                else if (roll > 93) return EnemyType::OrcCibernetico;
                else if (roll > 91) return EnemyType::PaladinCorrompido;
                else if (roll > 90) return EnemyType::Broodmother;
                else if (roll > 74) return EnemyType::Zergling;
                else if (roll > 59) return EnemyType::Hydra;
                else if (roll > 48) return EnemyType::MorphX;
                else if (roll > 36) return EnemyType::HunterDrone;
                else if (roll > 24) return EnemyType::Shooter;
                else if (roll > 12) return EnemyType::Kamikaze;
                else                return EnemyType::Tank;
            case ZoneID::KronosNexus:
                if      (roll > 92) return EnemyType::UndeadEnforcer;
                else if (roll > 88) return EnemyType::OrcCibernetico;
                else if (roll > 85) return EnemyType::PaladinCorrompido;
                else if (roll > 82) return EnemyType::Broodmother;
                else if (roll > 65) return EnemyType::Zergling;
                else if (roll > 49) return EnemyType::Hydra;
                else if (roll > 37) return EnemyType::MorphX;
                else if (roll > 26) return EnemyType::HunterDrone;
                else if (roll > 16) return EnemyType::KronosSentry;
                else if (roll > 8)  return EnemyType::Sniper;
                else                return EnemyType::Tank;
            case ZoneID::CursedFarm:
                if      (roll > 96) return EnemyType::ZombieLord;
                else if (roll > 82) return EnemyType::ZombieRager;
                else if (roll > 74) return EnemyType::Ghost;
                else if (roll > 44) return EnemyType::ZombieHorde;
                else                return EnemyType::Zombie;
            case ZoneID::Cemetery:
                if      (roll > 93) return EnemyType::ZombieLord;
                else if (roll > 80) return EnemyType::PoltergeistBoss;
                else if (roll > 62) return EnemyType::GhostElite;
                else if (roll > 38) return EnemyType::Ghost;
                else if (roll > 20) return EnemyType::ZombieRager;
                else                return EnemyType::Zombie;
            case ZoneID::DarkForest:
                if      (roll > 92) return EnemyType::BansheeHowler;
                else if (roll > 76) return EnemyType::ShadowWraith;
                else if (roll > 55) return EnemyType::Ghost;
                else if (roll > 40) return EnemyType::GhostElite;
                else if (roll > 22) return EnemyType::Zergling;
                else                return EnemyType::ZombieHorde;
            case ZoneID::GhostCity:
                if      (roll > 94) return EnemyType::BansheeHowler;
                else if (roll > 84) return EnemyType::ShadowWraith;
                else if (roll > 70) return EnemyType::HunterDrone;
                else if (roll > 56) return EnemyType::Shooter;
                else if (roll > 44) return EnemyType::KronosSentry;
                else if (roll > 24) return EnemyType::Ghost;
                else                return EnemyType::Zombie;
            case ZoneID::Catacombs:
                if      (roll > 90) return EnemyType::ZombieLord;
                else if (roll > 78) return EnemyType::UndeadEnforcer;
                else if (roll > 62) return EnemyType::ShadowWraith;
                else if (roll > 44) return EnemyType::ZombieRager;
                else if (roll > 24) return EnemyType::ZombieHorde;
                else                return EnemyType::Ghost;
            case ZoneID::AbandonedManor:
                if      (roll > 88) return EnemyType::PoltergeistBoss;
                else if (roll > 72) return EnemyType::BansheeHowler;
                else if (roll > 54) return EnemyType::GhostElite;
                else if (roll > 34) return EnemyType::ShadowWraith;
                else if (roll > 16) return EnemyType::Ghost;
                else                return EnemyType::ZombieRager;
            case ZoneID::InfernoZone:
                if      (roll > 95) return EnemyType::AlienBoss;
                else if (roll > 89) return EnemyType::OmegaBoss;
                else if (roll > 79) return EnemyType::Ghost;
                else if (roll > 69) return EnemyType::ZombieHorde;
                else if (roll > 57) return EnemyType::ZombieRager;
                else if (roll > 44) return EnemyType::Zombie;
                else if (roll > 33) return EnemyType::Broodmother;
                else if (roll > 19) return EnemyType::Hydra;
                else                return EnemyType::Zergling;
            default:
                return EnemyType::Scout;
        }
    };

    auto directorWeightFor = [&](EnemyType t) -> float {
        bool fast = (t == EnemyType::Scout || t == EnemyType::Kamikaze ||
                     t == EnemyType::Zergling || t == EnemyType::ZombieRager ||
                     t == EnemyType::ShadowWraith || t == EnemyType::OrcCibernetico ||
                     t == EnemyType::Ghost);
        bool ranged = (t == EnemyType::Shooter || t == EnemyType::Sniper ||
                       t == EnemyType::HunterDrone || t == EnemyType::KronosSentry ||
                       t == EnemyType::Hydra || t == EnemyType::PaladinCorrompido ||
                       t == EnemyType::BansheeHowler);
        bool tanky = (t == EnemyType::Tank || t == EnemyType::MorphX ||
                      t == EnemyType::Broodmother || t == EnemyType::UndeadEnforcer ||
                      t == EnemyType::Zombie || t == EnemyType::GhostElite ||
                      t == EnemyType::ZombieLord || t == EnemyType::PoltergeistBoss ||
                      t == EnemyType::AlienBoss || t == EnemyType::OmegaBoss);
        return director.spawnWeight(fast, ranged, tanky);
    };

    // Weighted draw up to 3 candidates from the zone table so EnemyDirector
    // actively adapts enemy composition while preserving each zone's fauna.
    int roll = GetRandomValue(0, 100);
    EnemyType type = pickForRoll(roll);
    float bestWeight = directorWeightFor(type);
    if (director.profile().adaptLevel > 0) {
        for (int pick = 0; pick < 2; ++pick) {
            int candRoll = GetRandomValue(0, 100);
            EnemyType candType = pickForRoll(candRoll);
            float candW = directorWeightFor(candType);
            if (candW > bestWeight && GetRandomValue(0, 99) < 75) {
                roll = candRoll;
                type = candType;
                bestWeight = candW;
            }
        }
    }

    // Capture starting index BEFORE emplace_back so vector reallocation never
    // leaves a dangling reference.
    size_t firstIdx = enemies.size();
    enemies.emplace_back(pos, type);

    // Zergling swarm — spawn 2 more in formation (StarCraft feel)
    // Validate bounds, safe zone, and obstacles identically to the primary spawn.
    if (type == EnemyType::Zergling) {
        for (int z = 0; z < 2; ++z) {
            float za = angle + (z == 0 ? 0.25f : -0.25f);
            float zd = 420.0f + z * 35.0f;
            Vector2 zp = {
                player.position.x + std::cos(za) * zd,
                player.position.y + std::sin(za) * zd
            };
            clampInsideOpenWorldBounds(zp, 120.0f);
            if (!inSafeZone(zp) && !isBlocked(zp)) {
                enemies.emplace_back(zp, EnemyType::Zergling);
            }
        }
    }

    // Apply scaling/elite to every newly created enemy (including swarm extras).
    size_t lastIdx = enemies.size();
    for (size_t idx = firstIdx; idx < lastIdx; ++idx) {
        Enemy& en = enemies[idx];

        // Scale enemy with player level — harder as you get stronger
        if (player.level > 1) {
            float scale = 1.0f + (player.level - 1) * 0.12f;
            en.health    *= scale;
            en.maxHealth *= scale;
            en.damage    *= (1.0f + (player.level - 1) * 0.08f);
            en.xpReward  = (int)(en.xpReward * scale);
        }

        // Global progression scaling — gets harder as kills and wave count rise
        {
            float gs = Enemy::getGlobalScaling(totalKills, anomalySystem.waveNumber);
            if (gs > 1.0f) {
                en.health    *= gs;
                en.maxHealth *= gs;
                en.damage    *= gs;
                en.speed     *= (1.0f + (gs - 1.0f) * 0.35f); // speed scales slower
                en.xpReward  = (int)(en.xpReward * gs);
            }
        }

        // Difficulty scaling
        {
            const DifficultySettings& diff = getDifficulty();
            en.health    *= diff.enemyHPMult;
            en.maxHealth *= diff.enemyHPMult;
            en.damage    *= diff.enemyDmgMult;
            en.speed     *= diff.enemySpeedMult;
        }

        // Gradiente por DISTÂNCIA do REFUGIO (mundo centrado na base): cada anel
        // de 1 zona (2560px) alem do centro endurece e recompensa mais.
        if (openWorldMode) {
            const float ZONE = (float)(Tilemap::OW_ZONE_W * Tilemap::tileSize);   // 2560
            const Vector2 wc = safeZoneCenter;   // base/hub, coracao da fase
            float dx = en.position.x - wc.x, dy = en.position.y - wc.y;
            float ring = std::max(0.0f, (sqrtf(dx*dx + dy*dy) - ZONE) / ZONE);
            if (ring > 0.0f) {
                float hpMul = 1.0f + ring * 0.22f, dmgMul = 1.0f + ring * 0.18f;
                en.health *= hpMul; en.maxHealth *= hpMul; en.damage *= dmgMul;
                en.xpReward = (int)(en.xpReward * (1.0f + ring * 0.20f));
            }
        }

        // Motor de Evolucao Infinita — Nivel de Ameaca + mutador ativo
        {
            float ts = threatStatMult();
            en.health    *= ts * mutatorHPMult();
            en.maxHealth *= ts * mutatorHPMult();
            en.damage    *= ts * mutatorDmgMult();
            en.speed     *= mutatorSpeedMult();
            en.xpReward   = (int)(en.xpReward * ts);
        }

        // Curva por FASE (mundo aberto): a mare inimiga endurece a cada mundo.
        // Fase 1 (ruinas) = normal; mundos seguintes +8% HP e +5% dano por fase.
        if (openWorldMode && owPhase > 0) {
            float phMul = 1.0f + owPhase * 0.08f;
            en.health    *= phMul;
            en.maxHealth *= phMul;
            en.damage    *= (1.0f + owPhase * 0.05f);
        }

        // Eligible for elites: skip ALL bosses (not just EnemyType::Boss) and Zerglings.
        if (!en.isBoss() && en.type != EnemyType::Zergling) {
            int pct = 12;
            if (openWorldMode) {
                const float ZONE = (float)(Tilemap::OW_ZONE_W * Tilemap::tileSize);
                float dx = en.position.x - safeZoneCenter.x, dy = en.position.y - safeZoneCenter.y;
                float ring = std::max(0.0f, (sqrtf(dx*dx + dy*dy) - ZONE) / ZONE);
                pct += (int)owPhase * 3 + (int)ring * 5;
            }
            pct = std::min(45, pct);
            if (GetRandomValue(0, 99) < pct)
                en.makeElite(GetRandomValue(0, 4));
            if (en.isElite && en.eliteMod == 1)
                en.armor = 8.0f + (float)owPhase * 4.0f;
        }
    }
}

void Game::applyEnemyScaling(Enemy& en) {
    if (player.level > 1) {
        float scale = 1.0f + (player.level - 1) * 0.12f;
        en.health    *= scale;
        en.maxHealth *= scale;
        en.damage    *= (1.0f + (player.level - 1) * 0.08f);
        en.xpReward   = (int)(en.xpReward * scale);
    }
    float gs = Enemy::getGlobalScaling(totalKills, anomalySystem.waveNumber);
    if (gs > 1.0f) {
        en.health    *= gs;
        en.maxHealth *= gs;
        en.damage    *= gs;
        en.speed     *= (1.0f + (gs - 1.0f) * 0.35f);
        en.xpReward   = (int)(en.xpReward * gs);
    }
    const DifficultySettings& diff = getDifficulty();
    en.health    *= diff.enemyHPMult;
    en.maxHealth *= diff.enemyHPMult;
    en.damage    *= diff.enemyDmgMult;
    en.speed     *= diff.enemySpeedMult;
    float ts = threatStatMult();
    en.health    *= ts * mutatorHPMult();
    en.maxHealth *= ts * mutatorHPMult();
    en.damage    *= ts * mutatorDmgMult();
    en.speed     *= mutatorSpeedMult();
    en.xpReward   = (int)(en.xpReward * ts);
    if (openWorldMode && owPhase > 0) {
        float phMul = 1.0f + owPhase * 0.08f;
        en.health    *= phMul;
        en.maxHealth *= phMul;
        en.damage    *= (1.0f + owPhase * 0.05f);
    }
}

void Game::spawnBoss() {
    float angle = GetRandomValue(0, 360) * DEG2RAD;
    Vector2 pos = {
        player.position.x + std::cos(angle) * 420.0f,
        player.position.y + std::sin(angle) * 420.0f
    };
    for (int i = 0; i < 16 && (isBlocked(pos) || inSafeZone(pos)); ++i) {
        angle = GetRandomValue(0, 360) * DEG2RAD;
        pos.x = player.position.x + std::cos(angle) * (420.0f + (i / 8) * 140.0f);
        pos.y = player.position.y + std::sin(angle) * (420.0f + (i / 8) * 140.0f);
    }
    clampInsideOpenWorldBounds(pos, 120.0f);
    enemies.emplace_back(pos, EnemyType::Boss);
    Enemy& boss = enemies.back();
    applyEnemyScaling(boss);
    const DifficultySettings& diff = getDifficulty();
    boss.health    *= diff.bossHPMult;
    boss.maxHealth *= diff.bossHPMult;
}

// ─── Companion System ─────────────────────────────────────────────────────────

void Game::spawnCompanion(CompanionType t) {
    // Spawn slightly offset from player
    float angle = GetRandomValue(0, 360) * DEG2RAD;
    Vector2 spawnPos = {
        player.position.x + std::cos(angle) * 60.f,
        player.position.y + std::sin(angle) * 60.f
    };
    companions.emplace_back(t);
    companions.back().position = spawnPos;
}

void Game::updateCompanions(float dt) {
    // Build a list of enemy raw pointers for companion AI
    std::vector<Enemy*> enemyPtrs;
    enemyPtrs.reserve(enemies.size());
    for (auto& e : enemies) {
        if (!e.isDead()) enemyPtrs.push_back(&e);
    }

    for (auto& c : companions) {
        if (!c.active) continue;
        c.update(dt, player.position, enemyPtrs);

        // Handle companion projectile requests (KyleReese)
        if (c.wantsToShoot && !c.isDead()) {
            projectiles.emplace_back(c.position, c.shootDir,
                c.shootDamage, c.shootRange,
                c.shootSpeed,  c.projectileColor);
        }

        // Handle companion AoE stomp (T800Ally skill)
        if (c.wantsAoE && !c.isDead()) {
            particles.spawnExplosion(c.position, {0, 180, 255, 255}, 20);
            triggerShake(4.f, 0.15f);
            for (auto& e : enemies) {
                if (e.isDead()) continue;
                if (Vector2Distance(c.position, e.position) <= c.aoeRadius) {
                    e.takeDamage(c.aoeDamage);
                    particles.spawnHit(e.position, {0, 200, 255, 255}, 5);
                }
            }
        }

        // ── Healer: cura continua enquanto o player esta no raio ──────────────
        // O Companion so SINALIZA (wantsHeal/healAmount); aplicar e do Game — e isso
        // nunca era lido, o que deixava Healer e LootDrone completamente inertes.
        if (c.wantsHeal && !c.isDead() && c.healAmount > 0.0f) {
            float before = player.health;
            player.heal(c.healAmount);
            audio.playHeal();
            companionHealAccum += player.health - before;
            if (companionHealAccum >= 5.0f) {   // 1 numero a cada ~5 HP (nao 1 por frame)
                damageNumbers.push_back({player.position, companionHealAccum,
                                         {0,210,80,255}, 1.0f, "+"});
                companionHealAccum = 0.0f;
            }
        }

        // ── LootDrone: puxa itens/orbes proximos DELE ate o player ────────────
        // Nao coleta direto: empurra pra dentro do raio do player e o pickup normal
        // (checkCollisions) resolve — sem duplicar a logica de cada tipo de item.
        if (c.wantsCollect && !c.isDead()) {
            const float PULL = 460.0f;
            for (auto& it : items) {
                if (it.pickedUp || it.pickupDelay > 0.0f) continue;
                if (Vector2Distance(c.position, it.position) > c.collectRadius) continue;
                Vector2 d = Vector2Normalize(Vector2Subtract(player.position, it.position));
                it.position.x += d.x * PULL * dt;
                it.position.y += d.y * PULL * dt;
            }
            for (auto& o : xpOrbs) {
                if (o.pickedUp) continue;
                if (Vector2Distance(c.position, o.position) > c.collectRadius) continue;
                Vector2 d = Vector2Normalize(Vector2Subtract(player.position, o.position));
                o.position.x += d.x * PULL * dt;
                o.position.y += d.y * PULL * dt;
            }
        }

        // Damage companions from enemies (melee contact)
        for (auto& e : enemies) {
            if (e.isDead() || c.isDead()) continue;
            float dist = Vector2Distance(c.position, e.position);
            if (dist <= c.radius + e.radius) {
                // Enemy deals contact damage to companion
                float contactDmg = e.damage * dt * 2.f;
                c.takeDamage(contactDmg);
            }
        }

        // Damage companions from enemy projectiles
        for (auto& ep : enemyProjectiles) {
            if (!ep.active || c.isDead()) continue;
            if (Vector2Distance(c.position, ep.position) <= c.radius + 5.f) {
                c.takeDamage(ep.damage);
                ep.active = false;
            }
        }
    }
}

void Game::drawCompanions() const {
    for (const auto& c : companions) {
        if (c.active) c.render();
    }
}

void Game::spawnOmegaBoss() {
    float angle = GetRandomValue(0, 360) * DEG2RAD;
    Vector2 pos = {
        player.position.x + std::cos(angle) * 480.0f,
        player.position.y + std::sin(angle) * 480.0f
    };
    for (int i = 0; i < 12 && tilemap.isWallAtPosition(pos); ++i) {
        angle = GetRandomValue(0, 360) * DEG2RAD;
        pos.x = player.position.x + std::cos(angle) * 480.0f;
        pos.y = player.position.y + std::sin(angle) * 480.0f;
    }
    clampInsideOpenWorldBounds(pos, 120.0f);
    Enemy omega(pos, EnemyType::OmegaBoss);
    // Scale with player level
    float lvlScale = 1.0f + (player.level - 1) * 0.2f;
    omega.health    *= lvlScale;
    omega.maxHealth *= lvlScale;
    omega.damage    *= (1.0f + (player.level - 1) * 0.12f);
    // Difficulty scaling for omega boss
    {
        const DifficultySettings& diff = getDifficulty();
        omega.health    *= diff.enemyHPMult * diff.bossHPMult;
        omega.maxHealth *= diff.enemyHPMult * diff.bossHPMult;
        omega.damage    *= diff.enemyDmgMult;
        omega.speed     *= diff.enemySpeedMult;
    }
    enemies.push_back(omega);
    showStoryBanner("!! OMEGA BOSS !!", "Uma ameaca de nivel extinção detectada. BOA SORTE.", 4.0f);
    triggerPlayerSpeech("PERIGO EXTREMO. Protocolo de sobrevivencia ativado!", 4.5f);
    audio.playBossRoar();
    triggerShake(12.0f, 0.5f);
}

void Game::spawnFinalBoss() {
    // NUCLEO KRONOS / Leviathan (NG+) / Archon (NG++) — final campaign boss.
    float minDist = std::max(520.0f, safeZoneRadius + 220.0f);
    float angle = GetRandomValue(0, 360) * DEG2RAD;
    Vector2 anchor = openWorldMode ? safeZoneCenter : player.position;
    Vector2 pos = {
        anchor.x + std::cos(angle) * minDist,
        anchor.y + std::sin(angle) * minDist
    };
    for (int i = 0; i < 24 && (isBlocked(pos) || inSafeZone(pos)); ++i) {
        angle = GetRandomValue(0, 360) * DEG2RAD;
        float dist = minDist + (i / 8) * 140.0f;
        pos.x = anchor.x + std::cos(angle) * dist;
        pos.y = anchor.y + std::sin(angle) * dist;
    }
    clampInsideOpenWorldBounds(pos, 140.0f);
    EnemyType bossType = newGamePlus >= 2 ? EnemyType::Archon :
                         newGamePlus >= 1 ? EnemyType::Leviathan : EnemyType::OmegaBoss;
    Enemy core(pos, bossType);
    core.isFinalBoss = true;
    float lvlScale = 1.0f + (player.level - 1) * 0.25f;
    core.health    *= lvlScale * 3.0f;
    core.maxHealth *= lvlScale * 3.0f;
    core.damage    *= (1.0f + (player.level - 1) * 0.14f) * 1.4f;
    {
        const DifficultySettings& diff = getDifficulty();
        core.health    *= diff.enemyHPMult * diff.bossHPMult;
        core.maxHealth *= diff.enemyHPMult * diff.bossHPMult;
        core.damage    *= diff.enemyDmgMult;
        core.speed     *= diff.enemySpeedMult;
    }
    enemies.push_back(core);
    finalBossSpawned = true;
    finalBossAlive   = true;
    const char* bossName = (newGamePlus >= 2) ? "ARCHON" :
                           (newGamePlus >= 1) ? "LEVIATHAN" : "OMEGA_CORE";
    TraceLog(LOG_INFO, "FINAL BOSS: spawned %s at (%.0f,%.0f) ngPlus=%d",
             bossName, pos.x, pos.y, newGamePlus);
    if (newGamePlus >= 2)
        showStoryBanner("== ARCHON DIMENSION ZERO ==", "A verdade alem do Nucleo. Nem os ceus te preparam.", 5.0f);
    else if (newGamePlus >= 1)
        showStoryBanner("== LEVIATHAN ==", "A forma verdadeira de KRONOS desperta.", 5.0f);
    else
        showStoryBanner("== NUCLEO KRONOS ==", "O coracao da IA. Destrua-o e liberte a humanidade.", 5.0f);
    triggerPlayerSpeech("KRONOS... e aqui que tudo termina. Por todos nos!", 5.0f);
    audio.playBossRoar();
    triggerShake(16.0f, 0.7f);
}

void Game::startNewGamePlus() {
    newGamePlus++;
    resetWorldState(false);

    owPhase = 0;
    storyChapter = 1;
    currentZone = ZoneID::LARuins;
    currentRegion = ZoneID::LARuins;
    const PhaseDef& pd0 = phaseDef(0);
    owPhaseGoal   = pd0.goal;
    owPhaseRadius = pd0.radius;
    owBossPhase   = pd0.boss;
    owPortalOpen  = false;
    owBossDown    = false;
    owPhaseKills  = 0;
    owKillsAtStart = enemiesKilled;

    tilemap.generateOpenWorld();
    tilemap.currentZone = ZoneID::LARuins;
    safeZoneCenter = worldCenter();
    setupWorldRegions();
    buildOpenWorldScenery();
    setupZoneNPCs(ZoneID::LARuins);
    audio.setZone(ZoneID::LARuins);
    spawnInterval = getZoneInfo(ZoneID::LARuins).spawnInterval / getDifficulty().spawnRateMult;

    player.position = safeZoneCenter;
    player.health   = player.maxHealth;
    activateZoneEnvironment(ZoneID::LARuins);

    showStoryBanner(TextFormat("NEW GAME+ %d", newGamePlus),
        "O KRONOS reconstruiu o mundo. Mais forte. Mais cruel.", 5.0f);
    triggerPlayerSpeech("De novo... desta vez eu acabo com isso de vez.", 4.0f);
    if (canAutoSave()) autoSave();
}

void Game::drawVictoryScreen() const {
    // Fundo escuro com brilho dourado pulsante
    DrawRectangle(0, 0, screenWidth, screenHeight, ColorAlpha(BLACK, 0.88f));
    float t     = victoryTimer;
    float pulse = 0.6f + 0.4f * sinf(t * 2.0f);

    // Raios de luz dourada saindo do centro
    int cx = screenWidth / 2, cy = screenHeight / 2;
    Color accent = (selectedEnding == 1) ? Color{0, 235, 255, 255}
                 : (selectedEnding == 2) ? Color{200, 90, 255, 255}
                                         : Color{255, 215, 80, 255};
    for (int i = 0; i < 24; i++) {
        float a  = i * (PI / 12.0f) + t * 0.3f;
        float len = 420.0f + 120.0f * sinf(t * 1.5f + i);
        Vector2 e = {cx + cosf(a) * len, cy + sinf(a) * len};
        DrawLineEx({(float)cx, (float)cy}, e, 2.0f, ColorAlpha(accent, 0.06f * pulse));
    }

    const char* title = Loc::tr("victory.title", "VITÓRIA");
    int tw = UiFont::measure(title, 68);
    UiFont::draw(title, cx - tw / 2 + 3, 55, 68, ColorAlpha(BLACK, 0.7f));
    UiFont::draw(title, cx - tw / 2,     52, 68, ColorAlpha(accent, pulse));

    const char* choose = Loc::tr("victory.choose_ending", "ESCOLHA O DESTINO DO NÚCLEO KRONOS [1/2/3]:");
    UiFont::draw(choose, cx - UiFont::measure(choose, 16) / 2, 134, 16, ColorAlpha(WHITE, 0.9f));

    struct EndOpt { const char* titleKey; const char* descKey; const char* fbT; const char* fbD; Color col; };
    const EndOpt opts[3] = {
        { "victory.end1_title", "victory.end1_desc", "DESTRUIR",        "Encerra a IA e liberta a humanidade.",   {255, 215, 80, 255} },
        { "victory.end2_title", "victory.end2_desc", "FUNDIR COM ARIA", "Reequilibra o mundo sob nova sintonia.", {0, 235, 255, 255}  },
        { "victory.end3_title", "victory.end3_desc", "ASSUMIR KRONOS",  "Você se torna o novo soberano digital.", {200, 90, 255, 255} },
    };
    const int cw = 290, ch = 138, gap = 22;
    const int sx = cx - (3 * cw + 2 * gap) / 2;
    const int sy = 176;
    for (int i = 0; i < 3; ++i) {
        int bx = sx + i * (cw + gap);
        bool sel = (selectedEnding == i);
        DrawPanel(bx, sy, cw, ch, sel ? opts[i].col : ColorAlpha(WHITE, 0.35f), sel ? 0.96f : 0.72f);
        if (sel) DrawRectangle(bx, sy, cw, 4, opts[i].col);
        const char* et = Loc::tr(opts[i].titleKey, opts[i].fbT);
        const char* ed = Loc::tr(opts[i].descKey, opts[i].fbD);
        UiFont::draw(TextFormat("[%d] %s", i + 1, et), bx + 16, sy + 18, 17, opts[i].col);
        UiFont::draw(ed, bx + 16, sy + 56, 13, ColorAlpha(WHITE, 0.85f));
    }

    // Active ending epilogue stats
    int statY = sy + ch + 38;
    const char* stats[] = {
        TextFormat("Nível alcançado: %d", player.level),
        TextFormat("Inimigos eliminados: %d", totalKills),
        TextFormat("Créditos acumulados: %d", player.credits),
    };
    for (int i = 0; i < 3; i++) {
        int w = UiFont::measure(stats[i], 16);
        UiFont::draw(stats[i], cx - w / 2, statY + i * 26, 16, ColorAlpha({180, 220, 255, 255}, 0.92f));
    }

    if (victoryTimer > 2.0f && ((int)(t * 2) % 2 == 0)) {
        std::string prompt = std::string("[N] ") + Loc::tr("victory.ng_plus", "NEW GAME+")
                           + "    [ENTER] " + Loc::tr("victory.menu", "voltar ao menu");
        int pw = UiFont::measure(prompt.c_str(), 18);
        UiFont::draw(prompt.c_str(), cx - pw / 2, statY + 104, 18, ColorAlpha(accent, 0.95f));
    }
}
