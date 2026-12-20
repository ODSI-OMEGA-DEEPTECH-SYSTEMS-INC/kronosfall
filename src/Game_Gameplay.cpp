// Game_Gameplay.cpp â€” loop de jogo e entrada (extraido de Game.cpp).
// Mesma classe Game: Game::update (loop principal) e Game::handleInput.
#include "Game.h"
#include "SkillTree.h"
#include "Item.h"
#include <raylib.h>
#include <raymath.h>
#include "rlgl.h"
#include <cmath>
#include <algorithm>
#include <string>

void Game::update(float dt) {
    // VITORIA — congela o mundo e mostra a tela de fim de jogo
    if (gameWon) {
        victoryTimer += dt;
        particles.update(dt);
        audio.updateMusic(dt);
        if (playerSpeechTimer > 0.0f) playerSpeechTimer -= dt;
        // Bot: registra a vitoria UMA vez e encerra o teste
        if (botController.active && !victoryReported) {
            victoryReported = true;
            botController.addLog("=== JOGO ZERADO! NUCLEO KRONOS DESTRUIDO ===");
            botController.addLog(TextFormat("Nivel final %d, kills %d", player.level, totalKills));
            botController.writeReport("bot_report_VITORIA.txt");
        }
        // Choose one of 3 canonical endings with 1 / 2 / 3
        if (IsKeyPressed(KEY_ONE))   { selectedEnding = 0; endingChosen = true; audio.playPickup(); }
        if (IsKeyPressed(KEY_TWO))   { selectedEnding = 1; endingChosen = true; audio.playPickup(); }
        if (IsKeyPressed(KEY_THREE)) { selectedEnding = 2; endingChosen = true; audio.playPickup(); }
        // Apos 2s: N = New Game+ (mantem o personagem, mundo recomeca mais
        // duro, boss final vira o Leviathan) ou ENTER volta ao menu principal
        if (victoryTimer > 2.0f && IsKeyPressed(KEY_N)) {
            startNewGamePlus();
            return;
        }
        if (victoryTimer > 2.0f && IsKeyPressed(KEY_ENTER)) {
            inMainMenu = true;
            gameWon = false;
        }
        return;
    }

    // Dark world scenery update
    darkWorld.update(dt);

    // Hack Tree — painel aberto pela tecla X pausa a simulacao
    if (showSkillTree) {
        updateSkillTreePanel();
        audio.updateMusic(dt);
        return;
    }

    // Tela de level up / evolucao — SO pausa quando o jogador escolheu abrir.
    if (showLevelUpScreen || showEvolutionScreen) {
        levelUpAnimTimer += dt;
        if (playerSpeechTimer > 0.0f) playerSpeechTimer -= dt;
        audio.updateMusic(dt);
        if (input.isPressedOnce(Action::NavCancel)) {
            showLevelUpScreen = false; showEvolutionScreen = false;
            return;
        }
        Vector2 vm = virtualizeMousePos(GetMousePosition());
        bool clicked = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        if (showEvolutionScreen) {
            if (input.isPressedOnce(Action::NavLeft))  evolutionChoice = (evolutionChoice - 1 + 3) % 3;
            if (input.isPressedOnce(Action::NavRight)) evolutionChoice = (evolutionChoice + 1) % 3;
            if (IsKeyPressed(KEY_A)) evolutionChoice = 0;
            if (IsKeyPressed(KEY_S)) evolutionChoice = 1;
            if (IsKeyPressed(KEY_D)) evolutionChoice = 2;
            int chosen = -1;
            if (input.isPressedOnce(Action::NavSelect)) chosen = evolutionChoice;
            if (input.isPressedOnce(Action::Skill1)) chosen = 0;
            if (input.isPressedOnce(Action::Skill2)) chosen = 1;
            if (input.isPressedOnce(Action::Skill3)) chosen = 2;
            // Mouse hover/click on 3 evolution cards (matching drawEvolutionScreen layout)
            for (int i = 0; i < 3; ++i) {
                int cw = 300, cg = 28;
                int sx = (screenWidth - (3 * cw + 2 * cg)) / 2 + i * (cw + cg);
                int sy = 165, ch = 310;
                if (vm.x >= sx && vm.x <= sx + cw && vm.y >= sy && vm.y <= sy + ch) {
                    evolutionChoice = i;
                    if (clicked) chosen = i;
                }
            }
            if (chosen >= 0) {
                applyEvolutionPath(chosen);
                if (pendingEvolutions > 0) pendingEvolutions--;
                if (pendingEvolutions <= 0) showEvolutionScreen = false;
            }
        } else {
            if (input.isPressedOnce(Action::NavLeft))  levelUpChoice = (levelUpChoice - 1 + 3) % 3;
            if (input.isPressedOnce(Action::NavRight)) levelUpChoice = (levelUpChoice + 1) % 3;
            if (IsKeyPressed(KEY_A)) levelUpChoice = 0;
            if (IsKeyPressed(KEY_S)) levelUpChoice = 1;
            if (IsKeyPressed(KEY_D)) levelUpChoice = 2;
            int chosen = -1;
            if (input.isPressedOnce(Action::NavSelect)) chosen = levelUpChoice;
            if (input.isPressedOnce(Action::Skill1)) chosen = 0;
            if (input.isPressedOnce(Action::Skill2)) chosen = 1;
            if (input.isPressedOnce(Action::Skill3)) chosen = 2;
            for (int i = 0; i < 3; ++i) {
                int cw = 280, cg = 30;
                int sx = (screenWidth - (3 * cw + 2 * cg)) / 2 + i * (cw + cg);
                int sy = 180, ch = 260;
                if (vm.x >= sx && vm.x <= sx + cw && vm.y >= sy && vm.y <= sy + ch) {
                    levelUpChoice = i;
                    if (clicked) chosen = i;
                }
            }
            if (chosen >= 0) {
                applyLevelUpChoice(chosen);
                if (pendingLevelUps > 0) pendingLevelUps--;
                if (pendingLevelUps > 0) {
                    levelUpChoice = 1;
                    generateLevelUpChoices();
                } else {
                    showLevelUpScreen = false;
                }
            }
        }
        return;
    }

    // Pulso visual do aviso de pontos disponiveis
    if (pendingNotifyPulse > 0.0f) pendingNotifyPulse -= dt;

    const bool modalBlocksHotkeys = chatActive || dialogOpen || shopSystem.open ||
                                    craftingSystem.open || showInventory ||
                                    showEquipment || showQuestLog || partyPanel ||
                                    premiumView;

    // Abrir a Hack Tree quando o JOGADOR quiser (tecla X)
    if (!modalBlocksHotkeys && input.isPressedOnce(Action::SkillTree) &&
        !inMainMenu && !paused && !showLevelUpScreen && !showEvolutionScreen &&
        player.health > 0.0f) {
        shopSystem.close(); craftingSystem.open = false;
        showInventory = false; showEquipment = false; showQuestLog = false;
        perkCursor    = 0;
        showSkillTree = true;
        return;
    }

    // Abrir tela de pontos quando o JOGADOR quiser (sem travar o jogo no level up)
    if (!modalBlocksHotkeys && !inMainMenu && !paused && player.health > 0.0f) {
        if (IsKeyPressed(KEY_L) && pendingLevelUps > 0) {
            shopSystem.close(); craftingSystem.open = false;
            showInventory = false; showEquipment = false; showQuestLog = false;
            levelUpChoice = 1;
            generateLevelUpChoices();
            showLevelUpScreen   = true;
            showEvolutionScreen = false;
            return;
        }
        if (IsKeyPressed(KEY_K) && pendingEvolutions > 0) {
            shopSystem.close(); craftingSystem.open = false;
            showInventory = false; showEquipment = false; showQuestLog = false;
            evolutionChoice     = 1;
            showEvolutionScreen = true;
            showLevelUpScreen   = false;
            return;
        }
    }

    // Bot: gasta pontos acumulados automaticamente (escolha 1 / meio)
    if (botController.active) {
        if (pendingLevelUps > 0) {
            generateLevelUpChoices();
            applyLevelUpChoice(1);
            pendingLevelUps--;
        }
        if (pendingEvolutions > 0) {
            applyEvolutionPath(1);
            pendingEvolutions--;
        }
        autoSpendSkillPoints();
    }

    // HIT-STOP — freezes gameplay simulation briefly on heavy impact.
    if (hitStopTimer > 0.0f) {
        hitStopTimer -= dt;
        particles.update(dt);
        return;
    }
    camPunch = std::max(0.0f, camPunch - dt * 5.5f);
    for (auto& d : decals) d.life -= dt;
    decals.erase(std::remove_if(decals.begin(), decals.end(),
        [](const GroundDecal& d){ return d.life <= 0.0f; }), decals.end());

    // F12 toggles the bot (ignored while typing in chat)
    if (!chatActive && IsKeyPressed(KEY_F12)) botController.toggle();

    // Debug hotkeys gated behind --debug CLI flag (and blocked in chat/modals).
    if (debugMode && !modalBlocksHotkeys) {
        if (IsKeyPressed(KEY_F9)) transitionToZone(ZoneID::InfernoZone);
        if (IsKeyPressed(KEY_P)) {
            int next = ((int)currentZone + 1) % 11;
            transitionToZone((ZoneID)next);
        }
    }

    shopSystem.update(dt);
    updatePremiumStore(dt);
    if (!chatActive) updateParty();

    // Cosméticos aplicados ao modelo do player: tinta da loja comum + skins premium.
    player.hasCosmeticTint = shopSystem.hasCosmeticColor;
    player.cosmeticTint    = shopSystem.playerColor;
    player.skinNeon        = store.ownsItem("skin_neon");
    player.skinDragon      = store.ownsItem("skin_dragon");
    player.petDrone        = store.ownsItem("pet_drone");
    craftingSystem.update(dt);

    // Pet Drone AI (active when player owns pet_drone): orbit, loot magnet, auto plasma bolt
    if (player.petDrone) {
        petDroneAngle += dt * 2.2f;
        petDronePos = { player.position.x + std::cos(petDroneAngle) * 58.0f,
                        player.position.y + std::sin(petDroneAngle) * 58.0f };
        for (auto& it : items) {
            if (it.pickedUp || it.pickupDelay > 0.0f) continue;
            float d = Vector2Distance(petDronePos, it.position);
            if (d < 240.0f && d > 8.0f) {
                Vector2 dir = Vector2Normalize(Vector2Subtract(player.position, it.position));
                it.position.x += dir.x * 380.0f * dt;
                it.position.y += dir.y * 380.0f * dt;
            }
        }
        for (auto& o : xpOrbs) {
            float d = Vector2Distance(petDronePos, o.position);
            if (d < 240.0f && d > 8.0f) {
                Vector2 dir = Vector2Normalize(Vector2Subtract(player.position, o.position));
                o.position.x += dir.x * 420.0f * dt;
                o.position.y += dir.y * 420.0f * dt;
            }
        }
        petDroneShootCD = std::max(0.0f, petDroneShootCD - dt);
        if (petDroneShootCD <= 0.0f && !enemies.empty()) {
            const Enemy* target = nullptr;
            float bestD = 360.0f;
            for (const auto& e : enemies) {
                if (e.isDead()) continue;
                float d = Vector2Distance(petDronePos, e.position);
                if (d < bestD) { bestD = d; target = &e; }
            }
            if (target) {
                Vector2 dir = Vector2Subtract(target->position, petDronePos);
                projectiles.emplace_back(petDronePos, dir, 14.0f + player.level * 2.0f,
                                         420.0f, 580.0f, Color{0, 255, 220, 255});
                petDroneShootCD = 1.6f;
            }
        }
    }

    // World Map ([M]) and Codex ([N]) pause gameplay interaction cleanly while open
    if (showWorldMap) {
        updateWorldMap();
        audio.updateMusic(dt);
        return;
    }
    if (showCodex) {
        updateCodexMenu();
        audio.updateMusic(dt);
        return;
    }

    // Spatial audio listener + destructible props + co-op ally bolt visuals
    audio.setListenerPosition(player.position);
    destructibles.update(dt);
    for (auto it = allyBolts.begin(); it != allyBolts.end();) {
        it->pos.x += it->vel.x * dt;
        it->pos.y += it->vel.y * dt;
        it->life -= dt;
        if (it->life <= 0.0f) it = allyBolts.erase(it);
        else ++it;
    }

    // Open-World dynamic events (Hack Terminal, Kronos Convoy, Elite Bounty)
    if (openWorldMode) {
        int evCredits = 0, evXP = 0;
        bool evDrop = false, evWave = false;
        Vector2 evDropPos = {0, 0}, evWavePos = {0, 0};
        worldEvents.update(dt, player.position, inSafeZone(player.position),
                           evCredits, evXP, evDrop, evDropPos, evWave, evWavePos);
        if (evWave) {
            if (worldEvents.current.type == WorldEventType::HackTerminal) {
                for (int k = 0; k < 4; ++k) {
                    float a = k * 1.5708f;
                    Vector2 sp = { evWavePos.x + std::cos(a) * 180.0f, evWavePos.y + std::sin(a) * 180.0f };
                    if (!inSafeZone(sp) && !isBlocked(sp)) {
                        enemies.emplace_back(sp, EnemyType::Scout);
                        applyEnemyScaling(enemies.back());
                    }
                }
            } else {
                EnemyType bt = (worldEvents.current.type == WorldEventType::KronosConvoy)
                               ? EnemyType::Tank : EnemyType::OrcCibernetico;
                enemies.emplace_back(evWavePos, bt);
                Enemy& target = enemies.back();
                target.makeElite(1);
                applyEnemyScaling(target);
                target.health *= 1.8f;
                target.maxHealth *= 1.8f;
            }
        }
        if (evCredits > 0 || evXP > 0) {
            player.credits += evCredits;
            totalCreditsEarned += evCredits;
            player.addXP(evXP);
            audio.playLevelUp();
            showStoryBanner(Loc::tr("event.complete", "EVENTO CONCLUÍDO!"),
                            TextFormat("+$%d  +%d XP", evCredits, evXP), 3.5f);
        }
        if (evDrop) {
            items.push_back(Item::createEliteDrop(evDropPos));
            particles.spawnLevelUp(evDropPos);
        }
    }

    // Dynamic biome weather wetness (feeds world.fs wet asphalt + specular reflection)
    {
        float targetWet = 0.0f;
        if (currentZone == ZoneID::GhostCity) targetWet = 0.85f;
        else if (currentZone == ZoneID::LARuins) targetWet = (std::sin((float)GetTime() * 0.06f) > 0.25f) ? 0.65f : 0.15f;
        weatherWetness += (targetWet - weatherWetness) * std::min(1.0f, dt * 0.45f);
    }

    // Endgame Arena / Boss Rush / Daily Seed wave director
    if (endgame.isActive()) {
        int outSpawn = 0;
        bool outBoss = false;
        if (endgame.update(dt, static_cast<int>(enemies.size()), outSpawn, outBoss)) {
            const float spawnR = 340.0f;
            for (int k = 0; k < outSpawn; ++k) {
                float ang = (6.2831853f * k) / std::max(1, outSpawn);
                Vector2 sp = { player.position.x + std::cos(ang) * spawnR,
                               player.position.y + std::sin(ang) * spawnR };
                clampInsideOpenWorldBounds(sp, 120.0f);
                EnemyType et = (k % 3 == 0) ? EnemyType::Tank : (k % 2 == 0) ? EnemyType::Shooter : EnemyType::Scout;
                enemies.emplace_back(sp, et);
                Enemy& e = enemies.back();
                applyEnemyScaling(e);
                float wm = 1.0f + endgame.currentWave() * 0.12f;
                e.maxHealth *= wm; e.health = e.maxHealth;
                if (endgame.currentWave() >= 2 && (k % 4 == 0)) e.makeElite(k % 6);
            }
            if (outBoss) {
                Vector2 bsp = { player.position.x + spawnR, player.position.y };
                clampInsideOpenWorldBounds(bsp, 140.0f);
                EnemyType bt = (endgame.currentWave() % 2 == 0) ? EnemyType::AlienBoss : EnemyType::Boss;
                enemies.emplace_back(bsp, bt);
                Enemy& b = enemies.back();
                applyEnemyScaling(b);
                float wm = 1.0f + endgame.currentWave() * 0.18f;
                b.maxHealth *= wm; b.health = b.maxHealth;
                audio.playBossRoar();
            }
            showStoryBanner(TextFormat("%s %d", Loc::tr("ARENA_WAVE", "ONDA"), endgame.currentWave()),
                            endgame.activeMutatorName().c_str(), 2.8f);
        }
    }

    // SlowMo timer (boss kill cinematic) — computed ONCE and applied to all gameplay updates
    float effectiveDt = dt;
    if (slowMoTimer > 0.0f) {
        slowMoTimer -= dt;
        effectiveDt = dt * 0.25f;
    }

    // Inferno zone — lava + geyser damage (AFTER pause/menu/hitstop guards; routed through takeDamage)
    if (infernoZone.active && !player.inSafeRefuge) {
        float lavaDmg = infernoZone.update(effectiveDt, player.position, player.isShielded());
        if (lavaDmg > 0.0f) {
            player.takeDamage(lavaDmg);
            audio.playPlayerHurt();
            hitFlashTimer = 0.22f;
            if (botController.active) {
                botController.damageEvents++;
                botController.totalDmgTaken += lavaDmg;
            }
        }
    }

    handleInput(dt);

    // Tutorial / achievement systems update (after input, before physics/combat)
    tutorial.update(effectiveDt);
    if (!tutorial.active && !tutorial.isSkipped() &&
        tutorial.currentStep == TutorialStep::Completed && !tutorialRewardGiven) {
        tutorialRewardGiven = true;
        player.addXP(500);
        player.credits += 100;
        totalCreditsEarned += 100;
        achievements.onCreditsEarned(totalCreditsEarned);
    }
    achievements.update(effectiveDt);
    totalPlaytime += dt;
    achievements.onPlaytime(totalPlaytime / 60.0f);

    player.update(effectiveDt);
    if (player.justLanded && isBlocked(player.position)) {
        // Push player out to nearest free cell when landing from a jump inside an obstacle.
        for (int ring = 1; ring <= 6; ++ring) {
            bool fixed = false;
            float rad = ring * 24.0f;
            for (int k = 0; k < 12; ++k) {
                float a = k * (6.283185f / 12.0f);
                Vector2 cand = { player.position.x + std::cos(a) * rad,
                                 player.position.y + std::sin(a) * rad };
                if (!isBlocked(cand)) { player.position = cand; fixed = true; break; }
            }
            if (fixed) break;
        }
    }
    player.updateSpeech(effectiveDt); // expires killStreak & speech timers
    updateCompanions(effectiveDt);
    particles.update(effectiveDt);
    if (!headless) background.update(effectiveDt);
    audio.updateMusic();

    // Light system — ambient mood per zone + dynamic day/night cycle.
    // Atmospheric rain/lightning only runs in actual dark zones (not sunny phases).
    {
        bool zoneIsDark = lightSystem.isDarkZone((int)currentZone);
        if (zoneIsDark != darkZoneActive) {
            darkZoneActive = zoneIsDark;
            if (zoneIsDark) anomalySystem.storm.startAtmospheric();
            else if (!anomalySystem.waveActive) anomalySystem.storm.stop();
        }
        lightSystem.setEnabled(true);
        Color tCol; float tDark;
        switch (currentZone) {
            case ZoneID::LARuins:       tCol = {228,206,172,255}; tDark = 0.20f; break;
            case ZoneID::Bunker:        tCol = {150,182,168,255}; tDark = 0.32f; break;
            case ZoneID::KronosForge:   tCol = {250,150, 90,255}; tDark = 0.26f; break;
            case ZoneID::KronosNexus:   tCol = {120,220,250,255}; tDark = 0.27f; break;
            case ZoneID::Cemetery:      tCol = {140,150,220,255}; tDark = 0.40f; break;
            case ZoneID::CursedFarm:    tCol = {206,190,120,255}; tDark = 0.30f; break;
            case ZoneID::GhostCity:     tCol = {150,168,210,255}; tDark = 0.42f; break;
            case ZoneID::DarkForest:    tCol = {120,200,140,255}; tDark = 0.37f; break;
            case ZoneID::Catacombs:     tCol = {170,130,180,255}; tDark = 0.44f; break;
            case ZoneID::AbandonedManor:tCol = {180,140,220,255}; tDark = 0.40f; break;
            case ZoneID::InfernoZone:   tCol = {255,120, 60,255}; tDark = 0.25f; break;
            default:                    tCol = {206,212,226,255}; tDark = 0.27f; break;
        }
        float k = 1.0f - expf(-dt * 0.8f);
        m_ambBaseDark += (tDark - m_ambBaseDark) * k;
        m_ambBaseCol.r = (unsigned char)(m_ambBaseCol.r + (tCol.r - m_ambBaseCol.r) * k);
        m_ambBaseCol.g = (unsigned char)(m_ambBaseCol.g + (tCol.g - m_ambBaseCol.g) * k);
        m_ambBaseCol.b = (unsigned char)(m_ambBaseCol.b + (tCol.b - m_ambBaseCol.b) * k);
        lightSystem.ambientColor = m_ambBaseCol;
        lightSystem.ambientDark  = m_ambBaseDark;

        worldClock += effectiveDt / 420.0f;
        if (worldClock >= 1.0f) worldClock -= 1.0f;
        float sun = sinf(worldClock * 6.2831853f - 1.5707963f) * 0.5f + 0.5f;
        worldSun = sun;
        lightSystem.ambientDark += (1.0f - sun) * 0.20f;
        if (lightSystem.ambientDark > 0.52f) lightSystem.ambientDark = 0.52f;
        Color d = lightSystem.ambientColor;
        Color n = { 104, 132, 196, 255 };
        lightSystem.ambientColor = {
            (unsigned char)(n.r + (int)((d.r - n.r) * sun)),
            (unsigned char)(n.g + (int)((d.g - n.g) * sun)),
            (unsigned char)(n.b + (int)((d.b - n.b) * sun)), 255 };
        collectDynamicLights();
        lightSystem.updateFlicker(dt);
        lightSystem.updatePlayerPos(player.position);
    }

    // Session time + story banner timer
    sessionTime += dt;
    if (storyBannerTimer  > 0.0f) storyBannerTimer  -= dt;
    if (playerSpeechTimer > 0.0f) playerSpeechTimer -= dt;

    // Tick down active chats timers and remove expired ones
    for (auto it = activeChats.begin(); it != activeChats.end();) {
        it->second.timer -= dt;
        if (it->second.timer <= 0.0f) {
            it = activeChats.erase(it);
        } else {
            ++it;
        }
    }

    if (shakeTimer > 0.0f) {
        shakeTimer -= dt;
        float env = std::max(0.0f, shakeTimer / 0.3f);
        float s   = shakeIntensity * env;
        float t   = shakeTimer * 40.0f;
        camera.offset = {screenWidth/2.0f  + std::cos(t * 1.3f) * s,
                         screenHeight/2.0f + std::sin(t)         * s};
    } else {
        camera.offset = {screenWidth/2.0f, screenHeight/2.0f};
    }

    // Smooth camera follow
    float camT = 1.0f - std::exp(-8.0f * dt);
    camera.target.x += (player.position.x - camera.target.x) * camT;
    camera.target.y += (player.position.y - camera.target.y) * camT;
    if (!buildingSystem.buildModeActive && !shopSystem.open && !craftingSystem.open && !showInventory) {
        float wh = GetMouseWheelMove();
        if (wh != 0.0f) { cameraZoom -= wh * 0.06f;
            if (cameraZoom < 0.85f) cameraZoom = 0.85f;
            if (cameraZoom > 1.50f) cameraZoom = 1.50f; }
    }

    // Câmera 3D (2.5D) acompanha o jogador — sempre ativa.
    updateCamera3D();

    // Mundo infinito: auto-gera/descarrega cenário em chunks ao redor do player.
    updateSceneryChunks(player.position);

    // E.1: amortiza a geração do cenário fixo em lotes por frame.
    streamSceneryBuild();

    // Eventos de guerra ambiente (Ruínas de LA / Cidade Fantasma): a cada 20-30s
    // um impacto distante cruza o céu — flash no horizonte, estrondo abafado e um
    // micro-tremor. Só visual/audio; nao toca vida/dano, entao o autoteste segue
    // determinista (o bot colhe/atira em coordenadas de mundo, nao do offset).
    if (openWorldMode &&
        (currentZone == ZoneID::LARuins || currentZone == ZoneID::GhostCity)) {
        if (owWarFlash > 0.0f) {
            owWarFlash -= dt;
            if (owWarFlash <= 0.0f) {
                if (shakeTimer <= 0.01f) triggerShake(1.8f, 0.22f);
                audio.playDistantExplosion();
            }
        }
        owWarTimer -= dt;
        if (owWarTimer <= 0.0f) {   // agenda o proximo impacto
            auto rf = []() { return (float)GetRandomValue(0, 1000) / 1000.0f; };
            owWarTimer = 20.0f + rf() * 12.0f;
            owWarFlash = 0.9f;
            owWarSeed  = rf() * 6.2832f;
            float d = 1100.0f + rf() * 420.0f;
            owWarPos  = { player.position.x + cosf(owWarSeed) * d,
                          player.position.y + sinf(owWarSeed) * d };
        }
    }

    // Open World region detection (SEM clamp de câmera — mundo é infinito)
    if (openWorldMode) {
        ZoneID newRegion = getRegionAt(player.position);
        if (newRegion != currentRegion) {
            currentRegion       = newRegion;
            currentZone         = newRegion;
            tilemap.currentZone = newRegion;
            achievements.onZoneVisited((int)newRegion);
            spawnInterval       = getZoneInfo(newRegion).spawnInterval / getDifficulty().spawnRateMult;
            audio.setZone(newRegion);

            for (auto& r : worldRegions)
                if (r.zoneType == newRegion && !r.discovered) { r.discovered = true; break; }

            // Anuncio UNICO da regiao: a barra do topo. Antes isto tambem ligava
            // zoneNameTimer e, na PRIMEIRA visita, o mesmo nome+descricao saia duas
            // vezes ao mesmo tempo (barra no topo + texto gigante no meio da tela).
            ZoneInfo zi = getZoneInfo(newRegion);
            showStoryBanner(zi.name.c_str(), zi.description.c_str(), 4.0f);

            switch (newRegion) {
                case ZoneID::Cemetery:
                    triggerPlayerSpeech("Lugar sombrio... almas presas aqui.", 3.0f); break;
                case ZoneID::CursedFarm:
                    triggerPlayerSpeech("Algo muito errado nessa fazenda...", 3.0f); break;
                case ZoneID::GhostCity:
                    triggerPlayerSpeech("Uma cidade inteira... silenciada.", 3.5f); break;
                case ZoneID::DarkForest:
                    triggerPlayerSpeech("Visibilidade zero. Cuidado com a nevoa.", 3.0f); break;
                case ZoneID::KronosForge:
                    triggerPlayerSpeech("Forja KRONOS. Calor extremo detectado.", 3.0f); break;
                case ZoneID::AbandonedManor:
                    triggerPlayerSpeech("Mansao abandonada. Presencas sobrenaturais.", 3.5f); break;
                case ZoneID::KronosNexus:
                    triggerPlayerSpeech("Nucleo do KRONOS. Fim da linha.", 4.0f); break;
                case ZoneID::Bunker:
                    triggerPlayerSpeech("Bunker NEXUS. Area aliada.", 2.5f); break;
                default: break;
            }

            bool isDark = lightSystem.isDarkZone((int)newRegion);
            darkZoneActive = isDark;
            lightSystem.setEnabled(isDark);
            if (isDark) {
                lightSystem.clear();
                lightSystem.addPlayerLight(player.position);
                lightSystem.addTorchLight({player.position.x + 350, player.position.y + 200});
                lightSystem.addTorchLight({player.position.x - 280, player.position.y + 310});
                lightSystem.addTorchLight({player.position.x + 180, player.position.y - 300});
                lightSystem.addTorchLight({player.position.x - 400, player.position.y - 180});
                lightSystem.addTorchLight({player.position.x + 120, player.position.y + 450});
                // Chuva e vento ambiente nas zonas sombrias
                anomalySystem.storm.startAtmospheric();
            } else if (!anomalySystem.waveActive) {
                // Saiu da zona sombria e nao ha onda — para a chuva
                anomalySystem.storm.stop();
            }

            infernoZone.active = (newRegion == ZoneID::InfernoZone);

            bool hasDarkScenery = ((int)newRegion >= (int)ZoneID::Cemetery &&
                                   newRegion != ZoneID::InfernoZone);
            if (hasDarkScenery) {
                // Seed DERIVADA da regiao + fase (deterministica): a mesma fase
                // sempre reestrutura o mesmo cenario sombrio ao voltar.
                unsigned int dseed = 0x343fdu * (unsigned int)((int)newRegion + 1)
                                   + (unsigned int)owPhase * 0x9e3779b9u;
                darkWorld.load((int)newRegion, dseed);
                // Dark scenery e gerado na origem da antiga grade 3x3 (hub em (1280,1280)).
                // O mundo agora e CENTRADO na base: translada a decoracao para o hub
                // (delta = safeZoneCenter - centro antigo = 0 nas fases atuais, mas
                // explicito caso a base um dia mude de lugar).
                darkWorld.applyWorldOffset({
                    safeZoneCenter.x - (float)(Tilemap::OW_ZONE_W * Tilemap::tileSize) / 2.0f,
                    safeZoneCenter.y - (float)(Tilemap::OW_ZONE_H * Tilemap::tileSize) / 2.0f });
            } else {
                darkWorld.active = false;
            }

            setupZoneNPCs(newRegion);

            // BOSS FINAL — ao chegar no Nucleo KRONOS, invoca o clímax do jogo
            if (newRegion == ZoneID::KronosNexus && !finalBossSpawned && !gameWon) {
                spawnFinalBoss();
            }
        }
    }

    // Hit flash timer (player takes damage)
    if (hitFlashTimer > 0.0f) hitFlashTimer -= dt;
    if (eliteFlashTimer > 0.0f) eliteFlashTimer -= dt;
    if (hurtDirTimer > 0.0f) hurtDirTimer -= dt;

    // Melee cooldown
    if (meleeCooldown > 0.0f) meleeCooldown -= dt;

    // Combo decay
    if (comboTimer > 0.0f) {
        comboTimer -= dt;
        if (comboTimer <= 0.0f) comboCount = 0;
    }

    // Footstep audio
    if (player.isMoving) {
        footstepTimer += dt;
        if (footstepTimer >= 0.30f) {
            audio.playFootstep();
            footstepTimer = 0.0f;
        }
    } else {
        footstepTimer = 0.0f;
    }

    // Ground equipment update + E-to-equip
    int nearEquipIdx = -1;
    float nearEquipDist = 60.0f;
    for (int i = 0; i < (int)groundEquips.size(); ++i) {
        auto& ge = groundEquips[i];
        ge.pulseTimer += dt;
        ge.lifetime   -= dt;
        float d = Vector2Distance(player.position, ge.position);
        if (d < nearEquipDist) { nearEquipIdx = i; nearEquipDist = d; }
    }
    if (nearEquipIdx >= 0 && input.isPressedOnce(Action::Interact) && !dialogOpen) {
        player.equipItem(groundEquips[nearEquipIdx].equip);
        groundEquips[nearEquipIdx].collected = true;
        audio.playPickup();
        particles.spawnLevelUp(groundEquips[nearEquipIdx].position);
    }
    groundEquips.erase(
        std::remove_if(groundEquips.begin(), groundEquips.end(),
                       [](const GroundEquipment& g){ return g.collected || g.lifetime <= 0.0f; }),
        groundEquips.end());

    // Damage numbers update
    for (auto& dn : damageNumbers) {
        dn.rise += 38.0f * dt;   // sobe em `rise`; no 3D pos.y e o eixo NORTE do chao
        dn.life -= dt;
    }
    damageNumbers.erase(
        std::remove_if(damageNumbers.begin(), damageNumbers.end(),
                       [](const DamageNumber& d){ return d.life <= 0.0f; }),
        damageNumbers.end());
    if (zoneNameTimer > 0.0f) zoneNameTimer -= dt;

    // Aviso ao CRUZAR a fronteira da zona segura (portao da base)
    if (openWorldMode) {
        bool nowInSafe = inSafeZone(player.position);
        player.inSafeRefuge = nowInSafe;   // invulnerável no refúgio (ninguém te mata na cidade)
        if (wasInSafeZone && !nowInSafe) {
            // Saindo da base para o perigo
            showStoryBanner("!! SAINDO DA ZONA SEGURA !!",
                            "Territorio hostil a frente. Fique alerta.", 3.0f);
            triggerPlayerSpeech("Saindo da base. Modo de combate ativo.", 2.5f);
        } else if (!wasInSafeZone && nowInSafe) {
            // Voltando para a base
            showStoryBanner("ZONA SEGURA",
                            "Voce esta protegido. Recupere-se e prepare-se.", 2.5f);
            triggerPlayerSpeech("De volta a base. Em seguranca.", 2.0f);
        }
        wasInSafeZone = nowInSafe;
    }

    // Motor de Evolucao Infinita — sobe ameaca e rotaciona mutadores
    updateEvolutionEngine(dt);

    // Coleta de recursos naturais (segurar H perto de um nó)
    updateResourceGathering(dt);

    // Multiplayer LAN — envia o estado local e recebe os outros jogadores
    if (netActive) {
        float vm = std::sqrt(player.velocity.x*player.velocity.x + player.velocity.y*player.velocity.y);
        net.sendState(player.position.x, player.position.y,
                      (int)player.charClass, player.facing, vm > 12.0f, player.health <= 0.0f);
        net.poll(dt);

        // Co-op world event & boss HP sync
        netEnemyHpTimer += dt;
        if (netEnemyHpTimer >= 0.45f) {
            netEnemyHpTimer = 0.0f;
            for (const auto& e : enemies) {
                if (e.isDead() || (!e.isBoss() && !e.isElite)) continue;
                int16_t sx = (int16_t)std::clamp((int)std::floor(e.position.x / 10.0f), -32768, 32767);
                int16_t sy = (int16_t)std::clamp((int)std::floor(e.position.y / 10.0f), -32768, 32767);
                uint32_t cid = ((uint32_t)(uint16_t)sx << 16) | (uint32_t)(uint16_t)sy;
                net.sendEnemyHp(cid, e.health, e.position.x, e.position.y);
                break; // one high-priority target per tick
            }
        }
        netWorldEvTimer += dt;
        if (netWorldEvTimer >= 1.5f && worldEvents.current.active) {
            netWorldEvTimer = 0.0f;
            net.sendWorldEvent((int)worldEvents.current.type, worldEvents.current.position.x,
                               worldEvents.current.position.y, worldEvents.current.progress,
                               worldEvents.current.completed);
        }
        for (const auto& ehp : net.drainEnemyHps()) {
            for (auto& e : enemies) {
                if (e.isDead() || (!e.isBoss() && !e.isElite)) continue;
                if (Vector2Distance(e.position, { ehp.x, ehp.y }) < 110.0f && ehp.hp < e.health) {
                    e.health = std::max(0.0f, ehp.hp);
                    break;
                }
            }
        }
        for (const auto& ev : net.drainWorldEvents()) {
            if (!worldEvents.current.active && !ev.done) {
                worldEvents.spawnEvent((WorldEventType)std::clamp(ev.type, 0, 2), { ev.x, ev.y }, owPhase);
            } else if (worldEvents.current.active && ev.progress > worldEvents.current.progress) {
                worldEvents.current.progress = ev.progress;
                if (ev.done) worldEvents.current.completed = true;
            }
        }
        for (const auto& rv : net.drainRevives()) {
            if (rv.target == myNetId && player.health < player.maxHealth * 0.5f) {
                player.health = player.maxHealth * 0.6f;
                audio.playHeal();
                particles.spawnLevelUp(player.position);
                triggerPlayerSpeech(Loc::tr("COOP_REVIVE", "REVIVIDO POR ALIADO!"), 2.5f);
            }
        }
        for (const auto& ap : net.drainAllyProjectiles()) {
            if (allyBolts.size() < 64) {
                Color bc = { (unsigned char)((ap.col >> 16) & 0xFF),
                             (unsigned char)((ap.col >> 8) & 0xFF),
                             (unsigned char)(ap.col & 0xFF), 255 };
                allyBolts.push_back({ { ap.x, ap.y }, { ap.vx, ap.vy }, bc, 0.9f });
            }
        }

        // Process incoming enemy deaths from network
        auto netDeaths = net.drainEnemyDeaths();
        for (uint32_t compId : netDeaths) {
            uint32_t cx = (compId >> 16) & 0xFFFF;
            uint32_t cy = compId & 0xFFFF;
            Vector2 netPos = { cx * 10.0f + 5.0f, cy * 10.0f + 5.0f };

            // Find closest local active enemy within 80 pixels
            Enemy* closest = nullptr;
            float minDist = 80.0f;
            for (auto& e : enemies) {
                if (e.isDead()) continue;
                float d = Vector2Distance(e.position, netPos);
                if (d < minDist) {
                    minDist = d;
                    closest = &e;
                }
            }
            if (closest) {
                closest->health = 0.0f;
                // Marca no PRÓPRIO inimigo (flag move junto na realocação do vetor) —
                // evita o use-after-free de guardar ponteiro em netKilledEnemies.
                closest->netKilled = true;
            }
        }

        // Process incoming chat messages from network
        auto incomingChats = net.drainChats();
        for (const auto& ch : incomingChats) {
            const std::string& senderId = ch.first;
            const std::string& text = ch.second;
            activeChats[senderId] = { text, 4.0f };
        }
    }

    // Animais / vida selvagem
    updateAnimals(effectiveDt);
    updateCityFolk(effectiveDt);

    // Spawn enemies — COM LIMITE para nao acumular sem fim (perf + estabilidade).
    // O cap escala um pouco com a dificuldade; bosses/minions ainda podem somar.
    {
        const int baseCap   = 55;
        const int diffBonus  = (int)difficulty * 12;   // Historia 0 .. Apocalipse +48
        const int enemyCap   = baseCap + diffBonus + threatLevel * 3; // mais ameaca = mais inimigos
        spawnTimer += dt;
        // Mutador "Invasao Total" acelera o spawn
        float dayNight = 0.62f + 0.38f * worldSun;   // noite: intervalo menor = mais inimigos
        float effectiveInterval = spawnInterval * mutatorSpawnMult() * dayNight;
        if (spawnTimer >= effectiveInterval) {
            // ZONA SEGURA: nao spawna inimigos enquanto o player esta no refugio
            if ((int)enemies.size() < enemyCap && !inSafeZone(player.position))
                spawnEnemy();
            spawnTimer = 0.0f;
        }
    }

    // Boss tambem nao surge dentro da zona segura.
    // Em FASE DE CHEFE o gatilho e a cota da fase: mata a cota -> o chefe aparece
    // -> so entao o portal abre. Da comeco, meio e fim para a fase.
    bool bossCue = openWorldMode
        ? (owBossPhase && owPhaseKills >= owPhaseGoal)
        : (enemiesKilled >= bossSpawnThreshold);
    if (bossCue && !bossSpawned && !inSafeZone(player.position)) {
        spawnBoss();
        bossSpawned = true;
        if (openWorldMode)
            showStoryBanner("O CHEFE APARECEU", "Derrote-o para abrir o portal.", 4.5f);
    }

    // Auto-save (com guarda de contexto: nao salva em combate de chefe,
    // transicao, dialogo, morte ou escolha pendente)
    saveTimer += dt;
    if (saveTimer >= 30.0f) { if (canAutoSave()) autoSave(); saveTimer = 0.0f; }

    // Update enemies and collect shooting requests
    struct PendingSummon { Vector2 pos; int count; };
    std::vector<PendingSummon> pendingSummons;
    int enemyIdx = 0;
    for (auto& enemy : enemies) {
        Vector2 prevPos = enemy.position;
        bool isMelee = (enemy.shootRange <= 40.0f);
        // Use real player position for ranged enemies so approachPoint never throws off aim.
        Vector2 aim = (enemy.isBoss() || !isMelee)
                    ? player.position
                    : director.approachPoint(enemyIdx++, enemy.position, player.position);
        enemy.update(effectiveDt, aim);

        // Colisao com paredes — inimigos NAO atravessam mais paredes.
        // Desliza ao longo da parede (separacao por eixo) em vez de parar seco.
        // Bosses voadores/sobrenaturais ignoram (atravessam de proposito).
        bool ghostly = (enemy.type == EnemyType::Ghost ||
                        enemy.type == EnemyType::GhostElite ||
                        enemy.type == EnemyType::ShadowWraith ||
                        enemy.type == EnemyType::BansheeHowler ||
                        enemy.type == EnemyType::PoltergeistBoss);
        auto blockedAt = [&](Vector2 p) {
            // Parede de TILE (grid do tilemap) OU estrutura de CHUNK (círculo físico
            // das construções geradas no infinito). Antes os inimigos só barravam
            // na parede de tile: andavam ATRAVESSADOS dentro do prédio de chunk.
            if (tilemap.isWallAtPosition(p)) return true;
            for (const auto& s : m_chunkSolids) {
                float dx = p.x - s.x, dy = p.y - s.y;
                if (dx*dx + dy*dy < s.z * s.z) return true;
            }
            return false;
        };
        if (!ghostly && blockedAt(enemy.position)) {
            Vector2 tryX = {enemy.position.x, prevPos.y};
            Vector2 tryY = {prevPos.x, enemy.position.y};
            if      (!blockedAt(tryX)) enemy.position = tryX;
            else if (!blockedAt(tryY)) enemy.position = tryY;
            else                      enemy.position = prevPos;
        }

        // ZONA SEGURA: inimigo que entra no refugio e empurrado para fora (recua).
        // O jogador fica seguro mesmo se for perseguido ate a base.
        if (inSafeZone(enemy.position)) {
            Vector2 away = { enemy.position.x - safeZoneCenter.x,
                             enemy.position.y - safeZoneCenter.y };
            float len = std::sqrt(away.x*away.x + away.y*away.y);
            if (len < 1.0f) { away = {1.0f, 0.0f}; len = 1.0f; }
            // Empurra forte; se entrou MUITO fundo, joga direto pra borda (não fica perseguindo).
            float push = enemy.speed * 4.0f * dt + 90.0f * dt;
            enemy.position.x += (away.x / len) * push;
            enemy.position.y += (away.y / len) * push;
            if (len < safeZoneRadius - 200.0f) {
                enemy.position.x = safeZoneCenter.x + (away.x / len) * (safeZoneRadius + 30.0f);
                enemy.position.y = safeZoneCenter.y + (away.y / len) * (safeZoneRadius + 30.0f);
            }
        }

        // Auto-evolution notification
        if (enemy.justEvolved) {
            enemy.justEvolved = false;
            if (Vector2Distance(enemy.position, player.position) < 420.0f) {
                const char* evolMsgs[] = {
                    "Inimigo evoluiu — cuidado!",
                    "Ameaca escalando!",
                    "Inimigo ficou mais forte!",
                    "Evolucao detectada — atencao!"
                };
                triggerPlayerSpeech(evolMsgs[GetRandomValue(0, 3)], 2.0f);
                triggerShake(3.0f, 0.18f);
            }
        }

        // Boss 3-phase transitions & Teleporter elite VFX
        if (enemy.justPhaseChanged) {
            enemy.justPhaseChanged = false;
            audio.playBossPhase();
            triggerShake(8.0f, 0.35f);
            particles.spawnExplosion(enemy.position, Color{255, 90, 220, 255}, 32);
            const char* pKey = (enemy.bossPhase >= 3) ? "BOSS_PHASE3" : "BOSS_PHASE2";
            const char* pDef = (enemy.bossPhase >= 3) ? "BOSS FASE 3 - FURIA TOTAL!" : "BOSS FASE 2!";
            showStoryBanner(Loc::tr(pKey, pDef), enemy.eliteModName(), 2.8f);
        }
        if (enemy.justTeleported) {
            enemy.justTeleported = false;
            particles.spawnExplosion(enemy.position, Color{190, 80, 255, 255}, 14);
        }

        // Contact damage
        if (!player.isShielded()) {
            float dmg = enemy.attackIfReady(dt, player.position);
            if (dmg > 0.0f) {
                player.takeDamage(dmg);
                audio.playPlayerHurt();
                noteHurtDir(enemy.position);
                // Mutador LUA DE SANGUE ou elite VAMPIRICO: inimigo se cura ao atingir
                if (mutatorBloodMoon())
                    enemy.health = std::min(enemy.maxHealth, enemy.health + dmg * 0.5f);
                if (enemy.isElite && enemy.eliteMod == 4)
                    enemy.health = std::min(enemy.maxHealth, enemy.health + dmg * 0.20f);
                hitFlashTimer = 0.25f;
                if (enemy.isElite || enemy.isBoss())
                    eliteFlashTimer = std::max(eliteFlashTimer, 0.35f);
                triggerShake(5.0f, 0.18f);
                botController.damageEvents++;
                botController.totalDmgTaken += dmg;
                // Low HP warning speech
                float hpPct = player.health / player.maxHealth;
                if (hpPct < 0.20f && playerSpeechTimer <= 0.0f) {
                    triggerPlayerSpeech("ALERTA: Integridade critica. Recuando!", 3.0f);
                } else if (hpPct < 0.40f && playerSpeechTimer <= 0.0f
                           && GetRandomValue(0,3) == 0) {
                    triggerPlayerSpeech("Dano severo detectado.", 2.5f);
                }
            }
        }

        // Enemy shoots (propagates enemy.shootRange instead of hardcoded 380px)
        // ZombieLord uses shootDamage <= 0 as a summon signal (do not emit a 0-dmg projectile).
        if (enemy.wantsToShoot) {
            if (enemy.type == EnemyType::ZombieLord && enemy.shootDamage <= 0.0f) {
                pendingSummons.push_back({enemy.position, 4});
            } else {
                enemyProjectiles.emplace_back(enemy.position, enemy.shootDirection,
                                              enemy.shootDamage, enemy.shootSpeed,
                                              enemy.projectileColor,
                                              std::max(380.0f, enemy.shootRange + 80.0f));
            }
        }

        // Kamikaze / Zergling explosion
        if (enemy.wantsToExplode && !enemy.isDead()) {
            bool isZergling = (enemy.type == EnemyType::Zergling);
            float explodeRadius = isZergling ? 60.0f : 110.0f;
            float dist = Vector2Distance(enemy.position, player.position);
            if (dist <= explodeRadius && !player.isShielded()) {
                float falloff = 1.0f - dist / explodeRadius;
                float dmg = isZergling ? 35.0f : enemy.damage;
                audio.playPlayerHurt();
                player.takeDamage(dmg * falloff);
                noteHurtDir(enemy.position);
                hitFlashTimer = 0.35f;
                triggerShake(isZergling ? 5.0f : 9.0f, 0.22f);
            }
            for (auto& other : enemies) {
                if (&other == &enemy || other.isDead()) continue;
                if (Vector2Distance(enemy.position, other.position) <= explodeRadius)
                    other.takeDamage(enemy.damage * 0.6f);
            }
            if (isZergling) {
                particles.spawnExplosion(enemy.position, {0,200,50,255}, 18);
                particles.spawnExplosion(enemy.position, {100,255,80,255}, 8);
            } else {
                particles.spawnExplosion(enemy.position, {255,120,0,255}, 25);
                particles.spawnExplosion(enemy.position, {255,220,80,255}, 12);
            }
            enemy.health = 0.0f; // guaranteed self-destruct regardless of scaling/shields
            enemy.wantsToExplode = false;
        }
    }

    // Deferred ZombieLord horde summons (respecting enemyCap, safe zone, obstacles)
    if (!pendingSummons.empty()) {
        const int summonCap = 55 + (int)difficulty * 12 + threatLevel * 3;
        for (const auto& s : pendingSummons) {
            for (int k = 0; k < s.count && (int)enemies.size() < summonCap; ++k) {
                float a = (float)k * (2.0f * PI / (float)std::max(1, s.count)) + GetRandomValue(0, 628) * 0.001f;
                Vector2 sp = { s.pos.x + std::cos(a) * 64.0f, s.pos.y + std::sin(a) * 64.0f };
                clampInsideOpenWorldBounds(sp, 120.0f);
                if (!inSafeZone(sp) && !isBlocked(sp)) {
                    enemies.emplace_back(sp, EnemyType::ZombieHorde, true);
                    applyEnemyScaling(enemies.back());
                }
            }
        }
    }

    // Separation steering with floor-based spatial grid (safe for negative coordinates)
    {
        const float CELL = 64.0f;
        std::unordered_map<long long, std::vector<int>> grid;
        grid.reserve(enemies.size() * 2);
        auto key = [](int cx, int cy) {
            return ((long long)cx << 32) ^ (long long)(unsigned int)cy;
        };
        for (int i = 0; i < (int)enemies.size(); ++i)
            grid[key((int)std::floor(enemies[i].position.x / CELL),
                     (int)std::floor(enemies[i].position.y / CELL))].push_back(i);

        for (int i = 0; i < (int)enemies.size(); ++i) {
            int cx = (int)std::floor(enemies[i].position.x / CELL);
            int cy = (int)std::floor(enemies[i].position.y / CELL);
            for (int ox = -1; ox <= 1; ++ox)
            for (int oy = -1; oy <= 1; ++oy) {
                auto it = grid.find(key(cx+ox, cy+oy));
                if (it == grid.end()) continue;
                for (int j : it->second) {
                    if (j <= i) continue;
                    float dx = enemies[i].position.x - enemies[j].position.x;
                    float dy = enemies[i].position.y - enemies[j].position.y;
                    float minDist = enemies[i].radius + enemies[j].radius + 4.0f;
                    float d2 = dx*dx + dy*dy;
                    if (d2 < minDist*minDist && d2 > 0.0001f) {
                        float d = std::sqrt(d2);
                        float push = (minDist - d) * 0.5f;
                        float nx = dx / d, ny = dy / d;
                        Vector2 ni = { enemies[i].position.x + nx * push, enemies[i].position.y + ny * push };
                        Vector2 nj = { enemies[j].position.x - nx * push, enemies[j].position.y - ny * push };
                        if (!isBlocked(ni) && !inSafeZone(ni)) enemies[i].position = ni;
                        if (!isBlocked(nj) && !inSafeZone(nj)) enemies[j].position = nj;
                    }
                }
            }
        }
    }

    // Group alert: if any enemy took damage, alert nearby (not-yet-alerted) allies.
    // Pular allies ja alertados evita trabalho O(n^2) redundante todo frame.
    for (auto& hit : enemies) {
        if (hit.hitFlashTimer > 0.05f) {
            for (auto& ally : enemies) {
                if (&ally != &hit && !ally.alerted) {
                    float d = Vector2Distance(hit.position, ally.position);
                    if (d < 200.0f) ally.alert();
                }
            }
        }
    }

    // Building system update
    {
        std::vector<Enemy*> enemyPtrs;
        enemyPtrs.reserve(enemies.size());
        for (auto& e : enemies) enemyPtrs.push_back(&e);
        buildingSystem.update(effectiveDt, player.position, &enemyProjectiles, enemyPtrs);

        int genCredits   = buildingSystem.collectCredits();
        int genMaterials = buildingSystem.collectMaterials();
        if (genCredits  > 0) {
            player.credits += genCredits;
            totalCreditsEarned += genCredits;
            achievements.onCreditsEarned(totalCreditsEarned);
            damageNumbers.push_back({player.position, (float)genCredits,  {255,220,0,255}, 1.2f, "$"});
        }
        if (genMaterials > 0) {
            materialMetal += genMaterials;
            for (int m = 0; m < genMaterials; ++m) {
                Item scrap;
                scrap.position = player.position;
                scrap.initFromType(ItemType::MetalScrap);
                scrap.pickedUp = true;
                player.inventory.push_back(scrap);
            }
        }

        // Building heals (latched cleanly once per healRate cycle)
        buildingSystem.healPlayerIfNear(player.position, player.health, player.maxHealth);

        // Spawn friendly projectiles (range and speed in correct order!)
        for (auto& shot : buildingSystem.pendingShots) {
            projectiles.emplace_back(shot.origin, shot.dir, shot.damage, shot.range, shot.speed, shot.color);
            particles.spawnHit(shot.origin, Color{255,220,120,255}, 5);
        }
    }

    // ── Anomaly Portal System ─────────────────────────────────────────────────
    if (!anomalySystem.hasActiveWave()) {
        anomalyWaveTimer += effectiveDt;
        if (anomalyWaveTimer >= anomalyWaveCooldown) {
            anomalyWaveTimer = 0.0f;
            int mapW = tilemap.width  * Tilemap::tileSize;
            int mapH = tilemap.height * Tilemap::tileSize;
            if (openWorldMode) {
                anomalySystem.spawnWave(mapW, mapH, player.position, safeZoneCenter, owPhaseRadius, safeZoneRadius);
            } else {
                anomalySystem.spawnWave(mapW, mapH, player.position);
            }
            tutorial.onPortalFound();
            triggerPlayerSpeech("Anomalias detectadas! Feche os portais!", 3.5f);
            showStoryBanner("!! ANOMALIA DETECTADA !!", "Feche todos os portais para continuar");
        }
    }
    anomalySystem.update(effectiveDt, player.position);

    // Spawn scaled enemies from portals (respecting enemy cap)
    {
        int portalEnemyType; Vector2 portalSpawnPos;
        auto isFree = [this](Vector2 pos) { return !isBlocked(pos) && !inSafeZone(pos); };
        if (anomalySystem.pollSpawn(portalEnemyType, portalSpawnPos, isFree)) {
            int enemyCap = 55 + (int)difficulty * 12 + threatLevel * 3;
            if ((int)enemies.size() < enemyCap) {
                enemies.emplace_back(portalSpawnPos, (EnemyType)portalEnemyType);
                applyEnemyScaling(enemies.back());
            }
        }
    }

    // Player projectiles vs portals
    for (auto& proj : projectiles) {
        if (!proj.active) continue;
        if (anomalySystem.checkProjectileHit(proj.position, proj.radius, proj.damage)) {
            proj.active = false;
            tutorial.onPortalFound();
        }
    }

    // All portals closed — reliably grant reward via latched flag
    if (anomalySystem.consumeWaveCompleted()) {
        totalPortalsClosed++;
        achievements.onPortalClosed(totalPortalsClosed);
        player.credits += 500;
        totalCreditsEarned += 500;
        achievements.onCreditsEarned(totalCreditsEarned);
        player.addXP(2500);
        triggerPlayerSpeech("Todas anomalias fechadas! Zona segura.", 3.5f);

        for (auto& q : quests) {
            if (!q.completed && q.active && q.type == QuestType::ClosePortal) {
                q.updateProgress(1);
                if (q.isComplete() && !q.rewardGiven) grantQuestRewards(q);
            }
        }
    }
    // ──────────────────────────────────────────────────────────────────────────

    updateProjectiles(effectiveDt);
    updateEnemyProjectiles(effectiveDt);
    updateItems(effectiveDt);
    updateXPOrbs(effectiveDt);
    checkCollisions(effectiveDt);
    drainLevelUps();      // credita os niveis ganhos neste frame (qualquer fonte)
    // A IA aprende com ESTE frame: distancia, movimentacao, ritmo de abate e dano
    // sofrido alimentam o diretor, que responde no spawn e na tatica.
    director.observe(dt, player.position, player.health, player.maxHealth,
                     enemiesKilled, (int)enemies.size());
    updatePhasePortal(dt);
    // ── LIMITE DA FASE ───────────────────────────────────────────────────────
    if (openWorldMode && owFadeTimer <= 0.0f) {
        Vector2 d = { player.position.x - safeZoneCenter.x, player.position.y - safeZoneCenter.y };
        float dl = sqrtf(d.x*d.x + d.y*d.y);
        if (dl > owPhaseRadius) {
            player.position.x = safeZoneCenter.x + d.x / dl * owPhaseRadius;
            player.position.y = safeZoneCenter.y + d.y / dl * owPhaseRadius;
            if (borderWarnTimer <= 0.0f) {
                borderWarnTimer = 2.0f;
                triggerPlayerSpeech("Barreira de KRONOS. Nao da pra ir alem daqui.", 2.5f);
            }
        }
        if (borderWarnTimer > 0.0f) borderWarnTimer -= dt;
    }
    checkPortalTransition();

    // Grito de "estou morrendo" quando a vida fica critica (antes de morrer)
    {
        float hpPct = player.health / player.maxHealth;
        if (hpPct > 0.0f && hpPct < 0.18f) {
            dyingCryCooldown -= dt;
            if (dyingCryCooldown <= 0.0f) {
                dyingCryCooldown = 4.0f;
                audio.playPlayerDeath();
                triggerPlayerSpeech("ESTOU MORRENDO! ME AJUDE!", 3.0f);
            }
        } else if (hpPct >= 0.30f) {
            dyingCryCooldown = 0.0f; // recuperou — pode gritar de novo se cair
        }
    }

    // Player death - respawn (prevents free phase boss skip & final boss softlock)
    if (player.health <= 0.0f) {
        audio.playPlayerDeath();
        triggerPlayerSpeech("NAO... nao acabou ainda!", 3.0f);
        totalDeaths++;
        if (botController.active) {
            botController.deathCount++;
            botController.addLog("MORTE EM COMBATE");
        }
        achievements.onDeathCount(totalDeaths);
        if (endgame.isActive()) {
            LeaderboardEntry entry;
            entry.date = EndgameManager::todayUtcDate();
            entry.seed = endgame.seed;
            entry.mode = (int)endgame.type;
            entry.wave = endgame.currentWave();
            entry.kills = endgame.kills;
            entry.score = endgame.computeScore();
            entry.charClass = (int)player.charClass;
            EndgameManager::recordLeaderboardRun("saves/leaderboard.txt", entry);
            if (store.loggedIn()) {
                store.submitLeaderboardAsync(entry.date, entry.mode, entry.wave, entry.kills, entry.score);
            }
            codex.save("saves/codex.txt");
            showStoryBanner(Loc::tr("LEADERBOARD", "FIM DA ARENA"),
                            TextFormat("%s %d  |  %s %d",
                                Loc::tr("ARENA_WAVE", "ONDA"), entry.wave,
                                Loc::tr("ARENA_SCORE", "SCORE"), entry.score), 4.0f);
            endgame.stop();
        }
        enemies.clear();
        bossSpawned = false;
        if (!gameWon) {
            finalBossAlive   = false;
            finalBossSpawned = false;
        }
        items.clear();
        projectiles.clear();
        enemyProjectiles.clear();
        xpOrbs.clear();
        particles.spawnExplosion(player.position, BLUE, 30);

        Vector2 arkPos;
        if (buildingSystem.getArkPosition(arkPos)) {
            player.position = arkPos;
            player.health   = player.maxHealth * 0.75f;
            triggerPlayerSpeech("Renascido na Arca. De volta a luta.", 3.0f);
        } else {
            player.health  = player.maxHealth * 0.6f;
            player.position = safeZoneCenter;
            triggerPlayerSpeech("De volta a base segura. Recupere-se e prepare-se.", 3.5f);
        }
    }

    // Process dead enemies
    nearNpcIndex = -1;
    std::vector<Enemy> splitSpawns;
    bool pendingOmega = false;

    for (auto it = enemies.begin(); it != enemies.end();) {
        if (it->isDead()) {
            // Check UndeadEnforcer resurrection BEFORE dropping loot/XP/kill credit!
            if (it->type == EnemyType::UndeadEnforcer && !it->hasRevived) {
                it->hasRevived = true;
                it->health     = it->maxHealth * 0.30f;
                particles.spawnExplosion(it->position, {160, 0, 220, 255}, 20);
                triggerShake(3.0f, 0.15f);
                ++it;
                continue;
            }

            if (it->shouldDropLoot()) {
                it->markLootDropped();

                if (!it->netKilled && netActive) {
                    int16_t sx = (int16_t)std::clamp((int)std::floor(it->position.x / 10.0f), -32768, 32767);
                    int16_t sy = (int16_t)std::clamp((int)std::floor(it->position.y / 10.0f), -32768, 32767);
                    uint32_t compId = ((uint32_t)(uint16_t)sx << 16) | (uint32_t)(uint16_t)sy;
                    net.sendEnemyDeath(compId);
                }

                playEnemyDeathSound(*it);   // som de morte por facção/tipo

                // "POP" de morte (juice): burst colorido em escala; elite/boss
                // congelam o mundo e tremem a camera — recompensa por abate.
                {
                    int burstCount = it->isBoss() ? 46 : it->isElite ? 24 : 12;
                    Color kCol = (it->isElite || it->isBoss()) ? Color{255,200,80,255} : it->bodyColor;
                    particles.spawnExplosion(it->position, kCol, burstCount);
                    particles.spawnHit(it->position, WHITE, it->isBoss() ? 16 : 6);
                    if (it->isBoss() || it->isElite) {
                        hitStopTimer = it->isBoss() ? 0.10f : 0.06f;
                        triggerShake(it->isBoss() ? 7.0f : 4.5f,
                                     it->isBoss() ? 0.30f : 0.14f);
                        camPunch = std::max(camPunch, it->isBoss() ? 0.07f : 0.045f);
                    }
                }
                // Decalque no chão: sangue (orgânicos) ou queimado (máquinas)
                {
                    using ET = EnemyType;
                    bool organic = (it->type==ET::Zergling||it->type==ET::Hydra||it->type==ET::Broodmother||
                                    it->type==ET::Zombie||it->type==ET::ZombieRager||it->type==ET::ZombieHorde||
                                    it->type==ET::AcidSpitter||it->type==ET::AbyssalEel||it->type==ET::MorphX||
                                    it->type==ET::CrimsonBat||it->type==ET::ChaosSpawn||it->type==ET::NeuralParasite);
                    float sz = it->isBoss() ? 28.0f : 12.0f + it->radius * 0.4f;
                    if (organic) addDecal(it->position, Color{120,20,18,255}, 0, sz);
                    else         addDecal(it->position, Color{30,28,26,255}, 1, sz);
                }

                // XP orb — scales by elite/boss status, evolTier, and difficulty
                int xpAmt = it->isElite ? it->xpReward * 2 :
                            (it->type == EnemyType::Boss) ? it->xpReward * 3 : it->xpReward;
                float tierMult = 1.0f + it->evolTier * 0.75f; // Lendário = 3.25x
                xpAmt = (int)(xpAmt * tierMult * getDifficulty().xpMult * mutatorDropMult());
                xpOrbs.emplace_back(it->position, xpAmt);

                // Credits drop — every kill drops some credits
                int credAmt = 0;
                switch (it->type) {
                    case EnemyType::Boss:        credAmt = GetRandomValue(150, 300); break;
                    case EnemyType::Tank:        credAmt = GetRandomValue(30, 60);   break;
                    case EnemyType::Shooter:     credAmt = GetRandomValue(20, 45);   break;
                    case EnemyType::MorphX:       credAmt = GetRandomValue(40, 80);   break;
                    case EnemyType::HunterDrone:     credAmt = GetRandomValue(35, 70);   break;
                    case EnemyType::KronosSentry:credAmt = GetRandomValue(25, 50);   break;
                    case EnemyType::Sniper:      credAmt = GetRandomValue(25, 55);   break;
                    case EnemyType::Kamikaze:    credAmt = GetRandomValue(10, 25);   break;
                    default:                     credAmt = GetRandomValue(8, 20);    break;
                }
                if (it->isElite) credAmt = (int)(credAmt * 2.5f);
                credAmt = (int)(credAmt * getDifficulty().creditMult * mutatorDropMult());
                if (credAmt > 0) {
                    // Scatter credits in a small arc so they're visible
                    int numCoins = std::min(credAmt / 10 + 1, 5);
                    int coinAmt  = credAmt / numCoins;
                    for (int ci = 0; ci < numCoins; ++ci) {
                        float ang = (float)GetRandomValue(0, 628) / 100.0f;
                        float rad = (float)GetRandomValue(20, 55);
                        Vector2 cp = {it->position.x + std::cos(ang)*rad,
                                      it->position.y + std::sin(ang)*rad};
                        Item coin = Item::createCredits(cp, coinAmt);
                        coin.pickupDelay = 0.4f + ci * 0.05f;
                        items.push_back(coin);
                    }
                }

                // ── ABSORÇÃO DE PODER (estilo V Rising): matar BOSS = buff PERMANENTE ──
                if (it->isBoss()) {
                    bossPowersAbsorbed++;
                    totalBossesKilled++;
                    achievements.onBossKilled(totalBossesKilled);
                    int kind = bossPowersAbsorbed % 4;
                    const char* pname = (kind==0) ? "+10% Vida Maxima" : (kind==1) ? "+10% Dano"
                                      : (kind==2) ? "+4% Defesa" : "+6% Velocidade";
                    player.absorbBossEssence(kind);   // buff PERMANENTE (mexe no base + recalcula)
                    showStoryBanner("PODER ABSORVIDO",
                        TextFormat("Essencia do boss: %s   (total: %d)", pname, bossPowersAbsorbed), 3.5f);
                    triggerShake(6.0f, 0.4f);
                }

                // Loot drop — elites always drop, others scaled by difficulty drop chance
                int dropRoll = GetRandomValue(0, 100);
                int dropThresh = std::min((int)(55 * getDifficulty().dropChanceMult), 95);
                if (it->isElite || dropRoll < dropThresh) {
                    float ang = (float)GetRandomValue(0, 628) / 100.0f;
                    Vector2 dp = {it->position.x + std::cos(ang)*35.0f,
                                  it->position.y + std::sin(ang)*35.0f};
                    Item drop = Item::createRandom(dp);
                    drop.pickupDelay = 0.5f;
                    bool fromOmega = (it->type == EnemyType::OmegaBoss);
                    drop.rarity = Item::rollRarity(fromOmega);
                    if ((int)difficulty >= (int)DifficultyLevel::Guerreiro) {
                        ItemRarity r2 = Item::rollRarity(fromOmega);
                        if ((int)r2 > (int)drop.rarity) drop.rarity = r2;
                    }
                    drop.applyRarityBonus();
                    drop.isNew = true;
                    drop.dropBeamTimer = (drop.rarity >= ItemRarity::Rare) ? 4.0f : 0.0f;
                    if (drop.rarity >= ItemRarity::Legendary && playerSpeechTimer <= 0.5f)
                        triggerPlayerSpeech("Item LENDARIO detectado!", 3.0f);
                    else if (drop.rarity == ItemRarity::Epic && playerSpeechTimer <= 0.5f)
                        triggerPlayerSpeech("Item Epico encontrado!", 2.0f);
                    items.push_back(drop);
                }
                // Tech chip drop — 20% base, 60% from bosses, scaled by difficulty
                int techChanceBase = (it->type == EnemyType::Boss) ? 60 :
                                     (it->isElite)                 ? 45 : 20;
                int techChance = std::min((int)(techChanceBase * getDifficulty().dropChanceMult), 95);
                if (GetRandomValue(0, 100) < techChance) {
                    float ang = (float)GetRandomValue(0, 628) / 100.0f;
                    Vector2 tp = {it->position.x + std::cos(ang)*45.0f,
                                  it->position.y + std::sin(ang)*45.0f};
                    Item tech = Item::createTech(tp);
                    tech.pickupDelay = 0.6f;
                    items.push_back(tech);
                }

                // ── Material drops for Crafting System ───────────────────────
                auto spawnMaterial = [&](ItemType mtype, const char* mname, Color mcol) {
                    float ang = (float)GetRandomValue(0, 628) / 100.0f;
                    float rad = (float)GetRandomValue(25, 55);
                    Vector2 mp = {it->position.x + std::cos(ang)*rad,
                                  it->position.y + std::sin(ang)*rad};
                    Item mat;
                    mat.position    = mp;
                    mat.type        = mtype;
                    mat.name        = mname;
                    mat.color       = mcol;
                    mat.radius      = 7.f;
                    mat.lifetime    = 40.f;
                    mat.pickupDelay = 0.4f;
                    mat.rarity      = ItemRarity::Uncommon;
                    items.push_back(mat);
                };

                switch (it->type) {
                    case EnemyType::Scout:
                    case EnemyType::Tank:
                    case EnemyType::Shooter:
                    case EnemyType::KronosSentry:
                        // MetalScrap — 40%
                        if (GetRandomValue(0, 99) < 40)
                            spawnMaterial(ItemType::MetalScrap, "Sucata Metal", {180,180,180,255});
                        break;
                    case EnemyType::Zergling:
                    case EnemyType::Hydra:
                    case EnemyType::Broodmother:
                        // AlienCarapace — 50%
                        if (GetRandomValue(0, 99) < 50)
                            spawnMaterial(ItemType::AlienCarapace, "Carapaca Alien", {60,255,80,255});
                        break;
                    case EnemyType::HunterDrone:
                        // PlasmaCore — 35%
                        if (GetRandomValue(0, 99) < 35)
                            spawnMaterial(ItemType::PlasmaCore, "Nucleo Plasma", {0,180,255,255});
                        break;
                    case EnemyType::MorphX:
                        // NanoFiber — 45% (T-1000 analogue)
                        if (GetRandomValue(0, 99) < 45)
                            spawnMaterial(ItemType::NanoFiber, "Fibra Nano", {0,220,200,255});
                        break;
                    case EnemyType::OmegaBoss:
                        // OmegaEssence — 100% garantido
                        spawnMaterial(ItemType::OmegaEssence, "Essencia Omega", {255,215,0,255});
                        break;
                    default:
                        break;
                }
                // ─────────────────────────────────────────────────────────────

                // Elite-exclusive: drop equipment on ground (player must walk to E to equip)
                if (it->isElite && GetRandomValue(0, 100) < 70) {
                    int tier = (it->eliteMod == 1) ? 2 : GetRandomValue(1, 2);
                    Equipment eq;
                    int roll = GetRandomValue(0, 5);
                    switch (tier) {
                        case 1: eq = (roll < 3) ? EDB::submetMilitar() : EDB::chipVel(); break;
                        case 2: eq = (roll < 2) ? EDB::rifleEnergia()  :
                                     (roll < 4) ? EDB::armaduraAvan()  : EDB::neuralLink(); break;
                        default: eq = EDB::canhaoEMP(); break;
                    }
                    // Add random affixes based on elite tier (higher tier = better rarity)
                    ItemRarity rarity = (tier >= 2) ? ItemRarity::Rare : ItemRarity::Uncommon;
                    if (GetRandomValue(0, 100) < 15) rarity = ItemRarity::Epic;
                    if (GetRandomValue(0, 100) < 3)  rarity = ItemRarity::Legendary;
                    eq = EDB::withRandomAffixes(eq, rarity);

                    if (!eq.isEmpty()) {
                        float ang = (float)GetRandomValue(0, 628) / 100.0f;
                        GroundEquipment ge;
                        ge.position = {it->position.x + std::cos(ang)*50.0f,
                                       it->position.y + std::sin(ang)*50.0f};
                        ge.equip    = eq;
                        groundEquips.push_back(ge);
                    }
                    // Elite drop: sometimes equipment (with affixes), sometimes materials
                    if (GetRandomValue(0, 100) < 30) {
                        items.push_back(Item::createWeaponDrop(it->position));
                    } else {
                        items.push_back(Item::createEliteDrop(it->position));
                    }
                    particles.spawnLevelUp(it->position);
                }

                enemiesKilled++;
                totalKills++;
                botController.killCount++;
                player.onKill();   // contador de streak, lifesteal do perk, falas de streak
                achievements.onKill(totalKills);
                achievements.onKillStreak(player.killStreak.count);
                totalKillsEver++;
                codex.recordKill(static_cast<int>(it->type));
                if (endgame.isActive()) endgame.recordKill(it->isBoss());
                if (openWorldMode) worldEvents.notifyTargetEnemyKilled(it->position);

                // VITORIA — o Nucleo KRONOS foi destruido
                if (it->isFinalBoss) {
                    finalBossAlive = false;
                    gameWon        = true;
                    victoryTimer   = 0.0f;
                    achievements.onDeathCount(totalDeaths); // unlocks no_death on 0-death victory
                    triggerShake(20.0f, 1.0f);
                    triggerPlayerSpeech("Acabou... a humanidade esta livre.", 6.0f);
                    audio.playLevelUp();
                }

                // Omega Boss trigger every 50 kills (desativado apos a vitoria)
                if (!gameWon && totalKills >= omegaKillThreshold) {
                    omegaKillThreshold += 50;
                    pendingOmega = true;   // spawn DEPOIS do loop de mortes (push aqui invalidaria `it`)
                }

                // First kill speech
                if (!firstKillTriggered && playerSpeechTimer <= 0.3f) {
                    firstKillTriggered = true;
                    static const char* fkl[] = { "Primeiro de muitos.", "NEXUS: 1. KRONOS: 0.", "Isso e por Lyra." };
                    triggerPlayerSpeech(fkl[GetRandomValue(0,2)], 2.5f);
                }
                // Player combat commentary (half-human reactions)
                if (enemiesKilled % 5 == 0 && playerSpeechTimer <= 0.5f) {
                    static const char* killLines[] = {
                        "Unidade neutralizada.", "Target eliminado.",
                        "Sistema de combate eficiente.", "Ameaca suprimida.",
                        "Protocolo de neutralizacao concluido.",
                        "Meus sensores detectam mais inimigos.", "Continuo a missao."
                    };
                    triggerPlayerSpeech(killLines[GetRandomValue(0,6)], 3.0f);
                }
                bool isBossKill = it->isBoss();
                if (isBossKill) {
                    static const char* bossLines[] = { "CHEFE ABATIDO. Missao cumprida.", "Um a menos pra humanidade.", "Era isso? Vim preparado.", "KRONOS - seu tempo acabou." };
                    triggerPlayerSpeech(bossLines[GetRandomValue(0,3)], 5.0f);
                }

                // Shake on kill
                triggerShake(4.0f, 0.12f);

                // Quest progress — respects targetEnemyType and family/zone quest filters
                for (auto& q : quests) {
                    if (q.completed || !q.active) continue;
                    if (q.type == QuestType::Kill) {
                        bool match = (q.targetEnemyType < 0 || q.targetEnemyType == (int)it->type);
                        if (q.id == "q_fantasmas") {
                            match = (it->type == EnemyType::Ghost || it->type == EnemyType::GhostElite);
                        } else if (q.id == "q_zumbis") {
                            match = (it->type == EnemyType::Zombie || it->type == EnemyType::ZombieHorde ||
                                     it->type == EnemyType::ZombieRager);
                        } else if (q.id == "q_nocturna") {
                            match = darkZoneActive;
                        }
                        if (match) q.updateProgress(1);
                    } else if (q.type == QuestType::KillBoss && isBossKill) {
                        if (q.targetEnemyType < 0 || q.targetEnemyType == (int)it->type)
                            q.updateProgress(1);
                        slowMoTimer = 1.8f;
                    }
                    if (q.isComplete() && !q.rewardGiven) grantQuestRewards(q);
                }

                // MorphX / Broodmother / DarkMatter death spawns
                if (it->type == EnemyType::MorphX && !it->hasSplit && !it->isMinion) {
                    it->hasSplit = true;
                    splitSpawns.emplace_back(it->position, EnemyType::MorphX, true);
                    Vector2 p2 = {it->position.x + 30, it->position.y - 20};
                    splitSpawns.emplace_back(p2, EnemyType::MorphX, true);
                } else if (it->type == EnemyType::Broodmother && !it->hasSplit) {
                    it->hasSplit = true;
                    for (int z = 0; z < 3; ++z) {
                        float a = z * 2.0944f;
                        splitSpawns.emplace_back(
                            Vector2{it->position.x + std::cos(a) * 32.0f, it->position.y + std::sin(a) * 32.0f},
                            EnemyType::Zergling);
                    }
                } else if (it->type == EnemyType::DarkMatter && !it->hasSplit && !it->isMinion) {
                    it->hasSplit = true;
                    for (int d = 0; d < 2; ++d) {
                        float a = d * 3.14159f;
                        splitSpawns.emplace_back(
                            Vector2{it->position.x + std::cos(a) * 26.0f, it->position.y + std::sin(a) * 26.0f},
                            EnemyType::DarkMatter, true);
                    }
                }
            }

            // Volatile elite: huge AoE explosion on death
            if (it->isElite && it->eliteMod == 2) {
                float aoe = 120.0f;
                for (auto& other : enemies) {
                    if (&other != &(*it) && !other.isDead() && Vector2Distance(it->position, other.position) < aoe) {
                        other.takeDamage(it->maxHealth * 0.4f);
                    }
                }
                if (Vector2Distance(it->position, player.position) < aoe && !player.isShielded()) {
                    audio.playPlayerHurt();
                    player.takeDamage(30.0f);
                    noteHurtDir(it->position);
                    hitFlashTimer = 0.35f;
                    eliteFlashTimer = std::max(eliteFlashTimer, 0.5f);
                }
                particles.spawnExplosion(it->position, {255, 0, 200, 255}, 28);
                audio.playExplosionBig();
                triggerShake(10.0f, 0.4f);
            } else {
                particles.spawnExplosion(it->position, it->isElite ?
                    Color{255,200,0,255} : it->bodyColor, it->isElite ? 18 : 10);
                audio.playExplosion();
            }

            it = enemies.erase(it);
        } else {
            ++it;
        }
    }

    for (auto& s : splitSpawns) enemies.push_back(s);

    if (pendingOmega) spawnOmegaBoss();

    // Check NPC proximity
    for (int i = 0; i < (int)npcs.size(); ++i) {
        if (npcs[i].isPlayerNear(player.position)) {
            nearNpcIndex = i;
            break;
        }
    }

    // Quest rewards + zone quests (targetZoneId >= 0 preferred, fallback to target)
    for (auto& q : quests) {
        int wantZone = (q.targetZoneId >= 0) ? q.targetZoneId : q.target;
        if (!q.completed && q.active && q.type == QuestType::Zone &&
            (int)currentZone == wantZone && !q.isComplete()) {
            q.updateProgress(q.target);
        }
        if (q.isComplete() && !q.rewardGiven) {
            grantQuestRewards(q);
        }
    }
}

void Game::movePlayerWithSlide(Vector2 direction, float dt) {
    float len = std::sqrt(direction.x * direction.x + direction.y * direction.y);
    if (len < 0.01f) return;
    direction.x /= len;
    direction.y /= len;

    float currentSpeed = player.speed *
                         (player.isOverloaded() ? 1.3f : 1.0f) *
                         (player.sprinting ? 1.7f : 1.0f);
    float t = 1.0f - std::exp(-24.0f * dt);
    Vector2 targetVel = {
        player.velocity.x + (direction.x * currentSpeed - player.velocity.x) * t,
        player.velocity.y + (direction.y * currentSpeed - player.velocity.y) * t
    };

    player.isMoving = true;
    player.moveRequested = true;

    // Slide X first, then Y, to allow movement along walls.
    player.position.x += targetVel.x * dt;
    if (isBlocked(player.position)) {
        player.position.x -= targetVel.x * dt;
        targetVel.x = 0.0f;
    }
    player.position.y += targetVel.y * dt;
    if (isBlocked(player.position)) {
        player.position.y -= targetVel.y * dt;
        targetVel.y = 0.0f;
    }

    player.velocity = targetVel;
    if (player.velocity.x > 12.0f) player.facing = 1;
    if (player.velocity.x < -12.0f) player.facing = -1;
}

void Game::handleInput(float dt) {
    if (paused || inMainMenu) return;

    // ── Chat absorbs all input when active ─────────────────────────────────────
    if (chatActive) {
        if (IsKeyPressed(KEY_ESCAPE)) {
            chatActive = false;
            chatInput.clear();
            return;
        }
        if (IsKeyPressed(KEY_ENTER)) {
            if (!chatInput.empty()) {
                if (netActive) {
                    net.sendChat(chatInput);
                }
                triggerPlayerSpeech(chatInput, 4.0f);
            }
            chatActive = false;
            chatInput.clear();
            return;
        }

        int key = GetCharPressed();
        while (key > 0) {
            if ((key >= 32) && (key <= 125) && (chatInput.size() < 64)) {
                chatInput.push_back((char)key);
            }
            key = GetCharPressed();
        }

        if (IsKeyPressed(KEY_BACKSPACE) && !chatInput.empty()) {
            chatInput.pop_back();
        }
        return;
    }

    // Modal overlays consume input before chat/gameplay
    if (tutorial.isBlockingInput() && !botController.active) {
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
            tutorial.completeStep(TutorialStep::Welcome);
        return;
    }

    if (partyPanel) {
        if (IsKeyPressed(KEY_O) || IsKeyPressed(KEY_ESCAPE)) partyPanel = false;
        return;
    }

    if (showEquipment) {
        if (IsKeyPressed(KEY_G) || IsKeyPressed(KEY_ESCAPE)) showEquipment = false;
        return;
    }

    if (showQuestLog) {
        if (IsKeyPressed(KEY_J) || IsKeyPressed(KEY_ESCAPE)) showQuestLog = false;
        float wh = GetMouseWheelMove();
        if (wh != 0.0f) questLogScroll -= (int)wh;
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) questLogScroll += 1;
        if (IsKeyPressed(KEY_UP)   || IsKeyPressed(KEY_W)) questLogScroll -= 1;
        int maxScroll = std::max(0, (int)quests.size() - 6);
        questLogScroll = std::max(0, std::min(questLogScroll, maxScroll));
        return;
    }

    // Avoid opening chat when pressing ENTER on an open phase portal
    bool nearOpenPortal = owPortalOpen && Vector2Distance(player.position, owPortalPos) < 105.0f;
    if (IsKeyPressed(KEY_ENTER) && !nearOpenPortal && !craftingSystem.open &&
        !shopSystem.open && !showInventory && !dialogOpen) {
        chatActive = true;
        chatInput.clear();
        return;
    }

    // ── Crafting system absorbs all input when open ───────────────────────────
    if (craftingSystem.open) {
        if (IsKeyPressed(KEY_ESCAPE)) { craftingSystem.open = false; return; }
        craftingSystem.handleInput();
        Equipment outEquip;
        Item      outItem;
        bool      gotEquip = false;
        bool      crafted  = false;
        if (IsKeyPressed(KEY_ENTER) && !craftingSystem.crafting)
            crafted = craftingSystem.tryCraft(player.inventory, outEquip, outItem, gotEquip);
        // [F] Re-roll affixes on currently equipped weapon
        if (IsKeyPressed(KEY_F) && !craftingSystem.crafting) {
            if (CraftingSystem::rerollEquipment(player.equippedWeapon, player.credits)) {
                player.applyEquipmentStats();
                audio.playLevelUp();
                particles.spawnLevelUp(player.position);
                triggerPlayerSpeech("Afixos reforjados!", 2.0f);
            } else {
                triggerPlayerSpeech("Precisa de arma equipada e créditos suficientes.", 2.2f);
            }
        }
        // [G] Roll/apply elemental socket mod on currently equipped weapon
        if (IsKeyPressed(KEY_G) && !craftingSystem.crafting && !player.equippedWeapon.isEmpty()
            && player.credits >= contentMod.socketRerollCost) {
            player.credits -= contentMod.socketRerollCost;
            int nextMod = 1 + (static_cast<int>(player.equippedWeapon.socketMod) % 4);
            player.equippedWeapon.socketMod = static_cast<WeaponSocket>(nextMod);
            audio.playSkillUnlock();
            particles.spawnLevelUp(player.position);
            triggerPlayerSpeech(TextFormat("SOCKET: %s",
                Equipment::socketName(player.equippedWeapon.socketMod)), 2.5f);
        }
        {
            Vector2 vm = virtualizeMousePos(GetMousePosition());
            bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
            bool closed = false;
            if (craftingSystem.handleMouse(vm, click, player.inventory, screenWidth, screenHeight,
                                           outEquip, outItem, gotEquip, closed))
                crafted = true;
            if (closed) { craftingSystem.open = false; return; }
        }
        if (crafted) {
            if (gotEquip) {
                player.equipItem(outEquip);
                particles.spawnLevelUp(player.position);
                audio.playLevelUp();
            } else {
                player.addItem(outItem); // goes straight to inventory instead of instant auto-consume
                audio.playPickup();
            }
            // Keep materialMetal/Carapace synced with inventory after crafting consumes materials
            materialMetal    = CraftingSystem::countMaterial(player.inventory, ItemType::MetalScrap);
            materialCarapace = CraftingSystem::countMaterial(player.inventory, ItemType::AlienCarapace);
        }
        return;
    }

    // ── Shop absorbs all input when open (skip NPC shop input while Premium Store tab is active) ──
    if (shopSystem.open) {
        if (premiumView) {
            if (IsKeyPressed(KEY_TAB)) shopSystem.close();
            return;
        }
        shopSystem.handleInput();
        Equipment outEquip;
        Item      outItem;
        bool      gotEquip    = false;
        bool      gotCosmetic = false;
        Color     cosmeticCol = WHITE;
        bool      bought      = false;
        if (IsKeyPressed(KEY_ENTER)) {
            bought = shopSystem.tryBuy(player.credits, outEquip, outItem,
                                       gotEquip, gotCosmetic, cosmeticCol);
        }
        {
            Vector2 vm = virtualizeMousePos(GetMousePosition());
            bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
            bool closed = false;
            if (shopSystem.handleMouse(vm, click, screenWidth, screenHeight, player.credits,
                                       outEquip, outItem, gotEquip, gotCosmetic, cosmeticCol, closed))
                bought = true;
            if (closed) { shopSystem.close(); return; }
        }
        if (bought) {
            if (gotEquip) {
                player.equipItem(outEquip);
                particles.spawnLevelUp(player.position);
                audio.playLevelUp();
            } else if (gotCosmetic) {
                particles.spawnLevelUp(player.position);
                audio.playPickup();
            } else {
                player.addItem(outItem); // goes straight into inventory for manual [F] use
                audio.playPickup();
            }
        }
        return;
    }

    // ── Inventory absorbs 1/2/3/U/X when open ────────────────────────────────
    if (showInventory) {
        player.handleInventoryInput();
        if (IsKeyPressed(KEY_X)) batchSalvageLowTier();
        bool lc = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        bool rc = IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);
        if (lc || rc) {
            Vector2 vm = virtualizeMousePos(GetMousePosition());
            if (player.handleInventoryMouse(vm, lc, rc)) showInventory = false;
        }
        if (IsKeyPressed(KEY_I) || IsKeyPressed(KEY_ESCAPE)) showInventory = false;
        return;
    }

    // World Map toggle ([M]), Codex toggle ([N]), Loadout swap ([F1]), Squad stance ([T])
    if (input.isPressedOnce(Action::WorldMap) && !chatActive && !dialogOpen &&
        !shopSystem.open && !craftingSystem.open && !showSkillTree && !showCodex) {
        showWorldMap = !showWorldMap;
        return;
    }
    if (input.isPressedOnce(Action::Codex) && !chatActive && !dialogOpen &&
        !shopSystem.open && !craftingSystem.open && !showSkillTree && !showWorldMap) {
        showCodex = !showCodex;
        codexCursor = 0;
        return;
    }
    if (input.isPressedOnce(Action::LoadoutSwap) && !chatActive && !dialogOpen) {
        player.swapLoadout();
        audio.playPickup();
        triggerPlayerSpeech(TextFormat("LOADOUT %d ATIVO", player.activeLoadout + 1), 1.8f);
    }
    if (input.isPressedOnce(Action::CompanionStance) && !chatActive && !dialogOpen) {
        int next = (static_cast<int>(squadStance) + 1) % 3;
        squadStance = static_cast<TacticalStance>(next);
        for (auto& c : companions) {
            c.stance = squadStance;
            if (squadStance == TacticalStance::Hold) c.holdAnchor = player.position;
        }
        triggerPlayerSpeech(TextFormat("ESQUADRÃO: %s", Companion::stanceName(squadStance)), 2.0f);
    }

    // Co-op quick revive ([R] near a downed ally)
    if (netActive && IsKeyPressed(KEY_R)) {
        for (const auto& p : net.peers()) {
            if (p.downed && Vector2Distance(player.position, { p.x, p.y }) <= 120.0f) {
                net.sendRevive(p.id);
                triggerPlayerSpeech(Loc::tr("COOP_REVIVE", "REVIVENDO ALIADO..."), 2.0f);
                break;
            }
        }
    }

    // Mouse no mundo: raycast no plano do chão 3D (pipeline 2.5D).
    Vector2 mouseWorld = mouseGround3D();

    // ── Bot controller decisions ──────────────────────────────────────────────
    updateBotControl(dt);
    // shouldQuit do bot (autotest) pedia return imediato do handleInput —
    // quitRequested so e setado ali dentro, entao o early-return e equivalente.
    if (quitRequested) return;

    // ── Clique numa fabrica/quartel = produzir unidade na hora ────────────────
    bool producedThisClick = false;
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !dialogOpen &&
        !buildingSystem.buildModeActive) {
        int r = buildingSystem.clickProduce(mouseWorld, player.credits);
        if (r == 1) {
            triggerPlayerSpeech("Unidade em producao!", 1.5f);
            audio.playPickup();
            producedThisClick = true;
        } else if (r == 2) {
            triggerPlayerSpeech("Creditos insuficientes.", 1.5f);
            producedThisClick = true;
        } else if (r == 3) {
            triggerPlayerSpeech("Limite de unidades atingido.", 1.5f);
            producedThisClick = true;
        }
    }

    // ── Clicar num NPC para conversar (selecao por clique) ────────────────────
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !dialogOpen &&
        !buildingSystem.buildModeActive && !producedThisClick) {
        // Testa o clique contra o NPC PROJETADO NA TELA (o modelo voxel é
        // alto e aparece acima dos "pés"; o chão sob o cursor cai atrás do NPC).
        Vector2 cs = virtualizeMousePos(GetMousePosition());
        for (int i = 0; i < (int)npcs.size(); ++i) {
            Vector2 ns = GetWorldToScreenEx({ npcs[i].position.x, 28.0f, npcs[i].position.y },
                                            camera3D, screenWidth, screenHeight);
            bool hit = Vector2Distance(cs, ns) <= 44.0f;   // tolerância em pixels (corpo)
            if (hit) {
                if (Vector2Distance(player.position, npcs[i].position) <= 160.0f) {
                    nearNpcIndex = i;
                    dialogOpen   = true;
                    dialogLine   = 0;
                    producedThisClick = true; // nao mover o player neste clique
                } else {
                    triggerPlayerSpeech("Preciso chegar mais perto para conversar.", 2.0f);
                }
                break;
            }
        }
    }

    // ── Selecao RTS: SO com SHIFT segurado (esquerdo sozinho = andar) ─────────
    // Assim segurar o esquerdo para CAMINHAR nunca desenha caixa de selecao.
    bool selectMod = input.isPressed(Action::RTSSelectModifier);
    if (!buildingSystem.buildModeActive && !dialogOpen) {
        if (selectMod && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !producedThisClick) {
            rtsDragStart = mouseWorld;
            rtsDragCur   = mouseWorld;
            rtsDragging  = true;   // entra em modo selecao imediatamente
        }
        if (rtsDragging && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            rtsDragCur = mouseWorld;
        }
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && rtsDragging) {
            Rectangle box = { rtsDragStart.x, rtsDragStart.y,
                              rtsDragCur.x - rtsDragStart.x,
                              rtsDragCur.y - rtsDragStart.y };
            int sel = buildingSystem.selectUnitsInBox(box);
            rtsHasUnits = (sel > 0);
            if (sel > 0) triggerPlayerSpeech(TextFormat("%d unidade(s) selecionada(s)", sel), 1.5f);
            rtsDragging = false;
        }
        // Se soltar SHIFT no meio do arrasto, cancela a selecao (volta a andar)
        if (rtsDragging && !selectMod) rtsDragging = false;

        // Right-click = move selected RTS units (consumes click so melee won't double-fire)
        if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && rtsHasUnits) {
            buildingSystem.orderMove(mouseWorld);
            producedThisClick = true;
        }
    }

    // ── Click-to-move (Diablo) — disabled while building or in dialogue ───────
    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) && !dialogOpen && !rtsDragging &&
        !buildingSystem.buildModeActive) {
        moveTarget = mouseWorld;
        hasTarget  = true;
        tutorial.onPlayerMoved();
    }

    // CORRER (segurar SHIFT via InputMap), PULAR (ESPAÇO) e DASH direcional com Perfect Dodge
    player.sprinting = input.isPressed(Action::Sprint);
    if (!dialogOpen && input.isPressedOnce(Action::Jump)) { player.startJump(); audio.playFootstep(); }
    bool airborne = player.isJumping && player.jumpZ > 8.0f;

    // Gamepad support (Xbox / DualSense / Steam Deck)
    Vector2 padMove = {0.0f, 0.0f};
    bool padDash = false, padAttack = false, padSkill[6] = {};
    if (IsGamepadAvailable(0)) {
        float lx = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X);
        float ly = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y);
        if (std::fabs(lx) > 0.18f) padMove.x = lx;
        if (std::fabs(ly) > 0.18f) padMove.y = ly;
        float rx = GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_X);
        float ry = GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_Y);
        if (rx * rx + ry * ry > 0.15f) {
            mouseWorld = { player.position.x + rx * 280.0f, player.position.y + ry * 280.0f };
        }
        padDash   = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT);
        padAttack = IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_TRIGGER_1) ||
                    IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_TRIGGER_2);
        padSkill[0] = padAttack;
        padSkill[1] = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT);
        padSkill[2] = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_UP);
        padSkill[3] = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_TRIGGER_1);
        padSkill[4] = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_TRIGGER_2);
        padSkill[5] = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_UP);
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT)) { paused = true; return; }
    }

    // WASD + Gamepad movement (disabled while dialogue is open)
    Vector2 moveInput = {0, 0};
    if (!dialogOpen) {
        if (input.isPressed(Action::MoveUp))    moveInput.y -= 1.0f;
        if (input.isPressed(Action::MoveDown))  moveInput.y += 1.0f;
        if (input.isPressed(Action::MoveLeft))  moveInput.x -= 1.0f;
        if (input.isPressed(Action::MoveRight)) moveInput.x += 1.0f;
        moveInput.x += padMove.x;
        moveInput.y += padMove.y;
        float wlen = std::sqrt(moveInput.x * moveInput.x + moveInput.y * moveInput.y);
        if (wlen > 1.0f) { moveInput.x /= wlen; moveInput.y /= wlen; wlen = 1.0f; }

        // Directional Dash (CTRL/V/Gamepad B) with Hades-style Perfect Dodge!
        if (input.isPressedOnce(Action::Dash) || padDash) {
            Vector2 ddir = (wlen > 0.1f) ? moveInput : Vector2Subtract(mouseWorld, player.position);
            Vector2 escTmp = {0, 0};
            bool inDanger = botController.findDangerEscape(player.position, escTmp);
            if (!inDanger) {
                for (const auto& ep : enemyProjectiles) {
                    if (ep.active && Vector2Distance(ep.position, player.position) < 120.0f) {
                        inDanger = true;
                        break;
                    }
                }
            }
            if (player.triggerDash(ddir, inDanger)) {
                audio.playFootstep();
                particles.spawnHit(player.position, inDanger ? Color{255, 220, 60, 255} : Color{0, 235, 255, 255}, inDanger ? 14 : 6);
                if (inDanger) {
                    slowMoTimer = 0.32f;
                    audio.playCritHit();
                    triggerShake(3.5f, 0.16f);
                    damageNumbers.push_back({player.position, 0.0f, Color{255, 220, 60, 255}, 1.3f,
                                             Loc::tr("hud.perfect_dodge", "ESQUIVA PERFEITA!")});
                }
            }
        }

        if (wlen > 0.0f && player.dashTimer <= 0.0f) {
            if (airborne) player.move(moveInput, dt);
            else          movePlayerWithSlide(moveInput, dt);
            hasTarget = false;
            tutorial.onPlayerMoved();
        } else if (player.dashTimer > 0.0f) {
            movePlayerWithSlide(player.dashDir, dt);
        }
    }

    // Move toward click target
    if (!dialogOpen && hasTarget) {
        Vector2 toTarget = {moveTarget.x - player.position.x,
                            moveTarget.y - player.position.y};
        float dist = std::sqrt(toTarget.x*toTarget.x + toTarget.y*toTarget.y);
        if (dist > 10.0f) {
            if (airborne) player.move({toTarget.x / dist, toTarget.y / dist}, dt);
            else          movePlayerWithSlide({toTarget.x / dist, toTarget.y / dist}, dt);
        } else {
            hasTarget = false;
        }
    }

    // ── Right-click → melee attack (blocked during build mode, dialogue, or RTS move) ───
    if ((IsMouseButtonDown(MOUSE_BUTTON_RIGHT) || botMeleeRequest) &&
        !dialogOpen && !buildingSystem.buildModeActive && !producedThisClick && meleeCooldown <= 0.0f) {
        meleeCooldown = 0.35f;
        tutorial.onPlayerAttacked();
        bool hitAny = false;
        float comboMult = 1.0f + std::min(comboCount, 10) * 0.15f;
        float baseDmg = player.getEffectiveDamage() * comboMult;
        for (auto& enemy : enemies) {
            if (enemy.isDead()) continue;
            float dist = Vector2Distance(player.position, enemy.position);
            if (dist <= player.attackRange) {
                bool isCrit = GetRandomValue(0, 99) < (int)(player.getCritChance() * 100.0f);
                float dmg = isCrit ? baseDmg * 1.8f : baseDmg;
                enemy.takeDamage(dmg);
                float vamp = player.getVampirism();
                if (vamp > 0.0f) player.heal(dmg * vamp);

                Vector2 kb = {enemy.position.x - player.position.x,
                              enemy.position.y - player.position.y};
                enemy.applyKnockback(kb, 220.0f);

                particles.spawnBloodSparks(enemy.position, enemy.bodyColor, 10);
                particles.spawnHit(enemy.position, WHITE, 4);
                audio.playHit();
                hitAny = true;
                comboCount++;
                comboTimer = 2.5f;
                Color col = isCrit ? Color{255,220,60,255} :
                            comboCount >= 5 ? Color{255,220,0,255} :
                            player.isOverloaded() ? Color{255,200,0,255} : Color{255,80,80,255};
                damageNumbers.push_back({enemy.position, dmg, col, isCrit ? 1.4f : 1.2f});
            }
        }
        if (hitAny) {
            triggerShake(3.5f, 0.12f);
            camPunch = std::max(camPunch, 0.045f);
            // HIT-STOP: micro-congelamento no impacto (mais forte em combos altos)
            hitStopTimer = (comboCount >= 5) ? 0.09f : 0.05f;
        }
    }


    // ── MIRA: o cursor define a direção, mas o aim assist GRUDA no inimigo
    //    mais perto do cursor (magnetismo de tiro). A direção vira sempre
    //    UNITÁRIA (antes escalava com a distância do mouse e o projétil corria
    //    em velocidades diferentes conforme a distância do cursor). O alvo
    //    travado é publicado para o retículo do HUD desenhar o lock.
    Vector2 aimDir = Vector2Subtract(mouseWorld, player.position);
    {
        hudAimLock = { -1.0f, -1.0f };          // reset por frame: trava só com inimigo sob o cursor
        const float M = 120.0f;                 // raio de magnetismo ao redor do cursor
        Vector2 best = { -1.0f, -1.0f };
        float bestD = M * M;
        for (const auto& e : enemies) {
            if (e.isDead()) continue;
            float dx = e.position.x - mouseWorld.x, dy = e.position.y - mouseWorld.y;
            float d = dx * dx + dy * dy;
            if (d < bestD) { bestD = d; best = e.position; }
        }
        if (best.x >= 0.0f) {
            aimDir = Vector2Subtract(best, player.position);
            hudAimLock = best;
        }
        float al = std::sqrt(aimDir.x * aimDir.x + aimDir.y * aimDir.y);
        if (al > 0.5f) { aimDir.x /= al; aimDir.y /= al; }
        else           { aimDir = { 1.0f, 0.0f }; }
    }

    // Combat skills 1-6 blocked during dialogue and build mode (where 1-8 pick buildings!)
    if (!dialogOpen && !buildingSystem.buildModeActive) {
    // Skill 1 - Laser
    if (input.isPressedOnce(Action::Skill1) && player.skills[0].isReady()) {
        player.useSkill(0, mouseWorld);
        tutorial.onSkillUsed();
        float dmg = player.getEffectiveDamage() + player.skills[0].damage;
        float s0Range = player.skills[0].range > 10.0f ? player.skills[0].range : 550.0f;
        projectiles.emplace_back(player.position, aimDir, dmg, s0Range, 620.0f, Color{0,255,255,255});
        int spread = 1 + SkillTree::statsFor(player.perkMask).laserBeams;
        float baseA = std::atan2(aimDir.y, aimDir.x);
        for (int k = 1; k <= spread; ++k) {
            for (int s : {-1, 1}) {
                float a = baseA + s * 0.12f * (float)k;
                Vector2 d = {std::cos(a), std::sin(a)};
                projectiles.emplace_back(player.position, d, dmg * 0.6f, s0Range, 560.0f,
                                         Color{0,200,255,180});
            }
        }
        particles.spawnHit(player.position, Color{0,255,255,255}, 8);
        audio.playLaser();
        triggerShake(2.2f, 0.10f);
        camPunch = std::max(camPunch, 0.05f);
        if (playerSpeechTimer <= 0.3f) triggerPlayerSpeech("Laser ativo!", 1.5f);
    }

    // Skill 2 - EMP Area (applies empShockTimer = 5.0s for Chain Overload synergy!)
    if ((input.isPressedOnce(Action::Skill2) || padSkill[1]) && player.skills[1].isReady()) {
        player.useSkill(1, mouseWorld);
        tutorial.onSkillUsed();
        float empDmg = player.skills[1].damage * (player.isOverloaded() ? 1.5f : 1.0f);
        for (auto& enemy : enemies) {
            if (enemy.isDead()) continue;
            if (Vector2Distance(player.position, enemy.position) <= player.skills[1].range) {
                enemy.takeDamage(empDmg);
                enemy.empShockTimer = 5.0f;
                enemy.applyKnockback({enemy.position.x - player.position.x,
                                      enemy.position.y - player.position.y}, 300.0f);
                particles.spawnHit(enemy.position, YELLOW, 10);
            }
        }
        particles.spawnExplosion(player.position, YELLOW, 25);
        audio.playEMP();
        triggerShake(4.0f, 0.18f);
        camPunch = std::max(camPunch, 0.06f);
        if (playerSpeechTimer <= 0.3f) triggerPlayerSpeech("EMP liberado!", 1.5f);
    }

    // Skill 3 - Plasma Grenade
    if (input.isPressedOnce(Action::Skill3) && player.skills[2].isReady()) {
        player.useSkill(2, mouseWorld);
        tutorial.onSkillUsed();
        float gDmg = player.skills[2].damage * (player.isOverloaded() ? 1.5f : 1.0f);
        projectiles.emplace_back(player.position, aimDir, gDmg,
                                 player.skills[2].range, 280.0f,
                                 Color{255,120,0,255}, true);
        audio.playLaser();
        if (playerSpeechTimer <= 0.3f) triggerPlayerSpeech("Granada de plasma!", 1.5f);
        triggerShake(1.8f, 0.08f);
        camPunch = std::max(camPunch, 0.03f);
    }

    // Skill 4 - Sobrecarga
    if (input.isPressedOnce(Action::Skill4) && player.skills[3].isReady()) {
        player.useSkill(3, mouseWorld);
        tutorial.onSkillUsed();
        player.overloadTimer = 8.0f + SkillTree::statsFor(player.perkMask).overloadBonus;
        particles.spawnLevelUp(player.position);
        audio.playLevelUp();
        if (playerSpeechTimer <= 0.3f) triggerPlayerSpeech("Sobrecarga ativada!", 2.0f);
    }

    // Skill 5 - Barreira de Escudo
    if (input.isPressedOnce(Action::Skill5) && player.skills[4].isReady()) {
        player.useSkill(4, mouseWorld);
        tutorial.onSkillUsed();
        player.shieldTimer = 4.0f;
        particles.spawnLevelUp(player.position);
        audio.playShield();
        if (playerSpeechTimer <= 0.3f) triggerPlayerSpeech("Barreira de escudo!", 2.0f);
    }

    // Skill 6 - Rajada
    if (input.isPressedOnce(Action::Skill6) && player.skills[5].isReady()) {
        player.useSkill(5, mouseWorld);
        tutorial.onSkillUsed();
        float baseAngle = std::atan2(aimDir.y, aimDir.x);
        float spread = 0.22f;
        float dmg = player.skills[5].damage * (player.isOverloaded() ? 1.5f : 1.0f);
        float s5Range = player.skills[5].range > 10.0f ? player.skills[5].range : 420.0f;
        int lo = -3 - SkillTree::statsFor(player.perkMask).burstProj;
        int hi =  4 + SkillTree::statsFor(player.perkMask).burstProj;
        for (int i = lo; i <= hi; ++i) {
            float angle = baseAngle + spread * (float)i;
            Vector2 d = {std::cos(angle), std::sin(angle)};
            Color col = (std::abs(i) <= 1) ? Color{0,255,100,255} : Color{0,200,80,200};
            projectiles.emplace_back(player.position, d, dmg, s5Range, 660.0f, col);
        }
        particles.spawnHit(player.position, Color{0,255,100,255}, 6);
        audio.playLaser();
        triggerShake(2.5f, 0.12f);
        camPunch = std::max(camPunch, 0.06f);
        if (playerSpeechTimer <= 0.3f) triggerPlayerSpeech("Rajada maxima!", 1.5f);
    }
    }

    // Contextual dialogue — first enemy nearby
    if (!firstCombatTriggered) {
        for (const auto& e : enemies) {
            if (Vector2Distance(player.position, e.position) < 400.0f) {
                firstCombatTriggered = true;
                static const char* lines[] = {
                    "Vou limpar essa zona.",
                    "KRONOS... sempre KRONOS.",
                    "Vem. Nao tenho o dia todo.",
                    "NEXUS nunca desiste."
                };
                triggerPlayerSpeech(lines[GetRandomValue(0, 3)], 2.5f);
                break;
            }
        }
    }

    // Surrounded by 5+ enemies
    if (surroundedCooldown > 0.0f) surroundedCooldown -= dt;
    if (surroundedCooldown <= 0.0f) {
        int nearby = 0;
        for (const auto& e : enemies) {
            if (Vector2Distance(player.position, e.position) < 220.0f) nearby++;
        }
        if (nearby >= 5) {
            surroundedCooldown = 8.0f;
            if (playerSpeechTimer <= 0.5f) {
                static const char* slines[] = {
                    "Cercado! Hora das skills.",
                    "Muitos... mas nao impossivel.",
                    "Vou derrubar todos!"
                };
                triggerPlayerSpeech(slines[GetRandomValue(0,2)], 2.5f);
            }
        }
    }

    // NPC dialog / Shop
    // E = conversar com o NPC proximo (TODOS contam sua historia em baloes).
    // Vendedores tambem conversam; a loja deles abre com [TAB].
    // [E] ou CLIQUE ESQUERDO (com diálogo aberto) avança a fala; ESC fecha.
    bool advanceDialog = input.isPressedOnce(Action::Interact) || (dialogOpen && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !producedThisClick);
    if (advanceDialog) {
        if (nearNpcIndex >= 0 && nearNpcIndex < (int)npcs.size()) {
            int nLines = (int)npcs[nearNpcIndex].dialogLines.size();
            if (nLines > 0) {
                if (!dialogOpen) { dialogOpen = true; dialogLine = 0; tutorial.onNPCTalked(); }   // inicia a historia
                else             { dialogLine = (dialogLine + 1) % nLines; } // avanca linha
            }
        }
    }

    // Toggle UI
    // Overlay keys — mutually exclusive: opening one closes all others
    if (IsKeyPressed(KEY_I)) {
        showInventory = !showInventory;
        showEquipment = false; showQuestLog = false;
        shopSystem.close(); craftingSystem.open = false;
    }
    if (IsKeyPressed(KEY_G)) {
        showEquipment = !showEquipment;
        showInventory = false; showQuestLog = false;
        shopSystem.close(); craftingSystem.open = false;
    }
    if (IsKeyPressed(KEY_J)) {
        showQuestLog = !showQuestLog;
        showInventory = false; showEquipment = false;
        shopSystem.close(); craftingSystem.open = false;
    }
    if (IsKeyPressed(KEY_TAB)) {
        if (shopSystem.open) { shopSystem.close(); }
        else {
            shopSystem.buildShop(-1, "NEXUS Supply Terminal");
            shopSystem.open = true;
            tutorial.onShopOpened();
            // Close everything else
            craftingSystem.open = false;
            showInventory = false; showEquipment = false; showQuestLog = false;
        }
    }
    if (IsKeyPressed(KEY_C)) {
        craftingSystem.open = !craftingSystem.open;
        if (craftingSystem.open) {
            shopSystem.close();
            showInventory = false; showEquipment = false; showQuestLog = false;
        }
    }
    if (IsKeyPressed(KEY_F5)) autoSave();

    // Companion spawn keys (capped at 4 active companions)
    if (IsKeyPressed(KEY_F2) && companions.size() < 4) spawnCompanion(CompanionType::MarcoVeil);
    if (IsKeyPressed(KEY_F3) && companions.size() < 4) spawnCompanion(CompanionType::Steel);
    if (IsKeyPressed(KEY_F4) && companions.size() < 4) spawnCompanion(CompanionType::Rex);

    // Poder de cura (estilo Diablo 3) — tecla Q (blocked in dialogue)
    if (!dialogOpen && IsKeyPressed(KEY_Q)) {
        if (player.potionReady()) {
            player.usePotion();
            particles.spawnLevelUp(player.position);
            audio.playLevelUp();
            triggerPlayerSpeech("Cura ativada!", 1.5f);
        } else {
            triggerPlayerSpeech(TextFormat("Cura recarregando (%.0fs)", player.healCooldown), 1.5f);
        }
    }

    // Building system (blocked in dialogue)
    if (!dialogOpen && IsKeyPressed(KEY_B)) buildingSystem.toggleBuildMode();

    // Tecla U — evoluir o predio mais proximo
    if (IsKeyPressed(KEY_U) && !buildingSystem.buildModeActive) {
        int r = buildingSystem.upgradeNearby(player.position, player.credits);
        if (r == 1)      { triggerPlayerSpeech("Estrutura evoluida!", 1.8f); audio.playLevelUp(); }
        else if (r == 2) triggerPlayerSpeech("Creditos insuficientes para evoluir.", 2.5f);
        else if (r == 3) triggerPlayerSpeech("Esta estrutura ja esta no nivel maximo.", 2.5f);
        else if (r == 0) triggerPlayerSpeech("Chegue perto de uma construcao para evoluir.", 2.5f);
    }

    if (buildingSystem.buildModeActive) {
        // Scroll wheel changes selected building type
        float wheel = GetMouseWheelMove();
        if (wheel > 0.f) buildingSystem.selectedType = (buildingSystem.selectedType + 1) % BuildingSystem::NUM_TYPES;
        if (wheel < 0.f) buildingSystem.selectedType = (buildingSystem.selectedType + BuildingSystem::NUM_TYPES - 1) % BuildingSystem::NUM_TYPES;

        // Number keys 1-8 select building
        for (int k = 0; k < BuildingSystem::NUM_TYPES; k++) {
            if (IsKeyPressed(KEY_ONE + k)) buildingSystem.selectedType = k;
        }

        // CLIQUE no painel do menu = escolher o predio (mouse virtualizado)
        Vector2 vmouse = virtualizeMousePos(GetMousePosition());
        int menuCell = buildingSystem.menuCellAt(vmouse, screenWidth, screenHeight);

        // Left click: se foi no menu -> seleciona; senao -> coloca no mapa
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && menuCell >= 0) {
            buildingSystem.selectedType = menuCell;
            audio.playPickup();
        } else if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && menuCell < 0) {
            // Unified economy: read real material totals from player.inventory (and bot counter fallback)
            int invMetal    = CraftingSystem::countMaterial(player.inventory, ItemType::MetalScrap);
            int invCarapace = CraftingSystem::countMaterial(player.inventory, ItemType::AlienCarapace);
            int availMetal    = std::max(materialMetal, invMetal);
            int availCarapace = std::max(materialCarapace, invCarapace);
            int creditCost = 0, metalCost = 0, carapaceCost = 0;
            bool ok = buildingSystem.tryPlace(mouseWorld, player.credits, availMetal, availCarapace,
                                              creditCost, metalCost, carapaceCost);
            if (ok) {
                player.credits -= creditCost;
                auto consumeInv = [&](ItemType t, int n) {
                    for (auto it = player.inventory.begin(); it != player.inventory.end() && n > 0; ) {
                        if (it->type == t) { it = player.inventory.erase(it); --n; }
                        else ++it;
                    }
                };
                consumeInv(ItemType::MetalScrap, metalCost);
                consumeInv(ItemType::AlienCarapace, carapaceCost);
                materialMetal    = std::max(0, materialMetal - metalCost);
                materialCarapace = std::max(0, materialCarapace - carapaceCost);
                audio.playPickup();
                triggerPlayerSpeech("Construido!", 1.2f);
            } else {
                const BuildingCost& c = BuildingSystem::COSTS[buildingSystem.selectedType];
                if (player.credits < c.credits) {
                    triggerPlayerSpeech(TextFormat("Faltam creditos: tem $%d, precisa $%d. Mate inimigos p/ ganhar.",
                                        player.credits, c.credits), 3.5f);
                } else if (availMetal < c.metalScrap) {
                    triggerPlayerSpeech(TextFormat("Falta Sucata de Metal: tem %d, precisa %d. Derrote robos/mecas.",
                                        availMetal, c.metalScrap), 3.5f);
                } else if (availCarapace < c.alienCarapace) {
                    triggerPlayerSpeech(TextFormat("Falta Carapaca Alien: tem %d, precisa %d. Derrote aliens.",
                                        availCarapace, c.alienCarapace), 3.5f);
                } else {
                    triggerPlayerSpeech("Nao da pra construir aqui (local bloqueado).", 2.5f);
                }
            }
        }
        // Right click / B again to cancel
        if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) buildingSystem.buildModeActive = false;
    }
}

