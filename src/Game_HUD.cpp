// Game_HUD.cpp — HUD e overlays 2D: recursos, paineis (personagem/objetivos/skills),
// quests, minimapa e os helpers de painel/barra. Extraido de Game.cpp. Mesma classe Game.
#include "Game.h"
#include <raylib.h>
#include <raymath.h>
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <vector>
#include <string>

// ─── UI helpers ──────────────────────────────────────────────────────────────

void Game::DrawPanel(int x, int y, int w, int h, Color border, float alpha) {
    DrawRectangle(x, y, w, h, ColorAlpha(Color{8,10,18,255}, alpha));
    // Angular corner cuts (cyberpunk style)
    int c = 6;
    DrawLine(x+c, y,   x+w-c, y,   ColorAlpha(border, 0.7f));
    DrawLine(x, y+c,   x, y+h-c,   ColorAlpha(border, 0.5f));
    DrawLine(x+c, y+h, x+w-c, y+h, ColorAlpha(border, 0.7f));
    DrawLine(x+w, y+c, x+w, y+h-c, ColorAlpha(border, 0.5f));
    DrawLine(x, y+c, x+c, y,       ColorAlpha(border, 0.6f));
    DrawLine(x+w-c, y, x+w, y+c,   ColorAlpha(border, 0.6f));
    DrawLine(x, y+h-c, x+c, y+h,   ColorAlpha(border, 0.6f));
    DrawLine(x+w-c, y+h, x+w, y+h-c, ColorAlpha(border, 0.6f));
}

void Game::DrawBarH(int x, int y, int w, int h, float pct, Color fill, Color bg) {
    DrawRectangle(x, y, w, h, bg);
    int filled = (int)(w * std::max(0.0f, std::min(1.0f, pct)));
    if (filled > 0) DrawRectangle(x, y, filled, h, fill);
    // Sheen on top of bar
    DrawRectangle(x, y, filled, h/3, ColorAlpha(WHITE, 0.12f));
    DrawRectangleLinesEx({(float)x,(float)y,(float)w,(float)h}, 1.0f,
                         ColorAlpha(fill, 0.4f));
}

// ─── UI ──────────────────────────────────────────────────────────────────────

void Game::drawHudAndOverlays() {
    // HUD de recursos coletados (madeira/pedra/ferro/prata/ouro)
    if (openWorldMode) drawResourceHUD();

    // ── HUD do Motor de Evolucao: Nivel de Ameaca + Mutador ativo ─────────────
    {
        int hx = screenWidth - 232, hy = 56;
        int hh = activeMutator == WorldMutator::None ? 24 : 42;
        DrawRectangle(hx, hy, 226, hh, ColorAlpha({8,12,26,255}, 0.86f));
        DrawRectangle(hx, hy, 3, hh, ColorAlpha({255,70,70,255}, 0.9f));
        int ac = 6;
        Color aB = ColorAlpha({255,90,90,255}, 0.65f);
        DrawLine(hx+ac, hy, hx+226-ac, hy, aB);
        DrawLine(hx+ac, hy+hh, hx+226-ac, hy+hh, aB);
        DrawLine(hx, hy+ac, hx+ac, hy, aB);
        DrawLine(hx+226-ac, hy, hx+226, hy+ac, aB);
        DrawLine(hx, hy+hh-ac, hx+ac, hy+hh, aB);
        DrawLine(hx+226-ac, hy+hh, hx+226, hy+hh-ac, aB);
        UiFont::draw(TextFormat("%s  Lv %d", Loc::tr("hud.threat", "AMEAÇA"), threatLevel), hx + 12, hy + 4, 14,
                     Color{255, 90, 90, 255});
        if (activeMutator != WorldMutator::None) {
            float pulse = 0.6f + 0.4f * std::sin((float)GetTime() * 3.0f);
            UiFont::draw(TextFormat("%s", mutatorName(activeMutator)), hx + 12, hy + 22, 12,
                     ColorAlpha(Color{180, 120, 255, 255}, pulse));
            float frac = 1.0f - (mutatorTimer / mutatorDuration);
            DrawRectangle(hx + 152, hy + 24, (int)(58 * frac), 5, Color{180,120,255,200});
            DrawRectangleLinesEx({(float)(hx+151),(float)(hy+23),60.f,7.f}, 1,
                                 ColorAlpha(Color{180,120,255,255}, 0.4f));
        }
    }

    // Indicador de ZONA SEGURA no HUD (centro-topo)
    if (openWorldMode && inSafeZone(player.position)) {
        const char* si = Loc::tr("hud.safe_zone", "ZONA SEGURA - prepare-se e construa sua base");
        int siw = UiFont::measure(si, 16);
        float pulse = 0.6f + 0.4f * std::sin((float)GetTime() * 3.0f);
        int szx = screenWidth/2 - siw/2 - 14, szy = 30;
        DrawRectangle(szx, szy, siw + 28, 26, ColorAlpha({6,18,28,255}, 0.9f));
        DrawRectangle(szx, szy, 3, 26, ColorAlpha({0,255,180,255}, 0.9f));
        int szc = 6;
        Color szB = ColorAlpha({0,230,160,255}, 0.7f);
        DrawLine(szx+szc, szy, szx+siw+28-szc, szy, szB);
        DrawLine(szx+szc, szy+26, szx+siw+28-szc, szy+26, szB);
        DrawLine(szx, szy+szc, szx+szc, szy, szB);
        DrawLine(szx+siw+28-szc, szy, szx+siw+28, szy+szc, szB);
        DrawLine(szx, szy+26-szc, szx+szc, szy+26, szB);
        DrawLine(szx+siw+28-szc, szy+26, szx+siw+28, szy+26-szc, szB);
        UiFont::draw(si, screenWidth/2 - siw/2, szy + 5, 16, ColorAlpha({0,255,180,255}, pulse));
    }
    // Progresso da FASE (abates ate o portal) — objetivo sempre visivel.
    // Fora do CENTRO: dock na esquerda, sob o capitulo/zona (nada de pill no meio).
    if (openWorldMode) {
        const char* pt = owPortalOpen
            ? "PORTAL ABERTO - siga o marcador e pressione [E]"
            : TextFormat("FASE %d  -  abates ate o portal: %d/%d",
                         owPhase + 1, owPhaseKills, owPhaseGoal);
        int pw = UiFont::measure(pt, 13);
        int pxx = 10, pyy = 56;
        DrawRectangle(pxx, pyy, pw + 28, 22, ColorAlpha({8,12,26,255}, 0.86f));
        DrawRectangle(pxx, pyy, 3, 22, ColorAlpha({0,235,255,255}, 0.9f));
        UiFont::draw(pt, pxx + 12, pyy + 4, 13,
                 owPortalOpen ? Color{0,255,180,255} : Color{210,220,235,255});
        DrawLine(pxx, pyy + 22, pxx + pw + 28, pyy + 22, ColorAlpha({0,235,255,255}, 0.35f));
        DrawLine(pxx + 6, pyy + 22, pxx + 14, pyy + 22, ColorAlpha({0,235,255,255}, 0.7f));
        DrawLine(pxx + pw + 14, pyy + 22, pxx + pw + 22, pyy + 22, ColorAlpha({0,235,255,255}, 0.7f));
    }
    drawStoryBanner();
    drawPhaseFade();
    drawPlayerSpeech();
    if (paused) drawPauseMenu();
    if (showLevelUpScreen)   drawLevelUpScreen();
    if (showEvolutionScreen) drawEvolutionScreen();
    if (gameWon)             drawVictoryScreen();

    // Shop overlay (fullscreen, drawn last so it's on top)
    if (shopSystem.open) {
        shopSystem.render(player.credits, screenWidth, screenHeight);
        drawPremiumStore();   // aba premium por cima da loja comum (tecla TAB)
    }

    // Crafting overlay
    if (craftingSystem.open) {
        craftingSystem.render(player.inventory, screenWidth, screenHeight);
    }

    // Grupo / aliança (indicador sempre visível + painel com tecla O)
    drawPartyPanel();

    // Open-world dynamic event tracker banner
    if (openWorldMode) worldEvents.renderHUD(screenWidth, screenHeight);

    // Endgame Arena / Boss Rush wave & score badge
    if (endgame.isActive()) {
        int ew = 320, eh = 34;
        int ex = screenWidth / 2 - ew / 2, ey = 62;
        DrawPanel(ex, ey, ew, eh, GOLD, 0.90f);
        UiFont::draw(TextFormat("%s %d  |  %s %d  |  %s",
            Loc::tr("ARENA_WAVE", "ONDA"), endgame.currentWave(),
            Loc::tr("ARENA_SCORE", "SCORE"), endgame.computeScore(),
            endgame.activeMutatorName().c_str()),
            ex + 12, ey + 9, 13, GOLD);
    }

    // World Map overlay ([M])
    if (showWorldMap) drawWorldMap();

    // Codex / Bestiary overlay ([N])
    if (showCodex) drawCodexMenu();

    // Settings overlay (F10)
    if (showSettings) drawSettingsMenu();
}

void Game::drawUI() const {
    Color C_cyan  = {0, 210, 255, 255};
    Color C_red   = {220, 30, 30, 255};
    Color C_gold  = {255, 190, 0, 255};
    Color C_green = {0, 210, 80, 255};

    // ── Top bar ───────────────────────────────────────────────────────────────
    DrawRectangle(0, 0, screenWidth, 26, ColorAlpha(BLACK, 0.78f));
    DrawLine(0, 26, screenWidth, 26, ColorAlpha(C_cyan, 0.35f));
    DrawLine(0, 24, 12, 24, ColorAlpha({255,180,40,255}, 0.7f));
    DrawLine(screenWidth - 12, 24, screenWidth, 24, ColorAlpha({0,235,255,255}, 0.7f));
    DrawLine(12, 24, 12, 26, ColorAlpha({255,180,40,255}, 0.7f));
    DrawLine(screenWidth - 12, 24, screenWidth - 12, 26, ColorAlpha({0,235,255,255}, 0.7f));
    DrawRectangle(0, 26, 6, 2, ColorAlpha({0,235,255,255}, 0.8f));
    DrawRectangle(screenWidth - 6, 26, 6, 2, ColorAlpha({0,235,255,255}, 0.8f));

    // Chapter + zone
    ZoneInfo info = getZoneInfo(currentZone);
    UiFont::draw(TextFormat("CAP.%d | %s", storyChapter, info.name.c_str()),
                 10, 5, 14, ColorAlpha(C_cyan, 0.9f));

    // Center — kills + credits + gems + time (compact, generous spacing)
    UiFont::draw(TextFormat("ABATIDOS: %d   $%d   %.0fs", enemiesKilled, player.credits, sessionTime),
                 screenWidth/2 - 220, 6, 13, ColorAlpha(WHITE, 0.65f));
    // Gems premium (saldo do backend) — destaque em magenta
    UiFont::draw(TextFormat("GEMS %d", store.gems()),
                 screenWidth/2 + 20, 6, 13, Color{225,120,255,255});

    // Right of top bar — dynamically right-aligned with clean gap after GEMS
    const char* topHint = "[Q]Cura [I]Itens [M]Mapa [N]Codex [F1]Load [T]Esq [B]Base";
    UiFont::draw(topHint, screenWidth - UiFont::measure(topHint, 11) - 12, 6, 11, ColorAlpha(C_cyan, 0.70f));

    // ── PAINEL DE CONTROLES (lado esquerdo) — visivel quando o bot esta off ────
    if (!botController.active && !showLevelUpScreen && !showEvolutionScreen &&
        !shopSystem.open && !craftingSystem.open) {
        int cx = 8, cy = openWorldMode ? 128 : 56, cw = 188;
        struct Ctl { const char* key; const char* label; Color col; };
        static const Ctl ctls[] = {
            {"Q",      "Cura (pocao + regen)",   {0,255,120,255}},
            {"I",      "Inventario / Equipar",   {0,235,255,255}},
            {"O",      "Grupo / Aliança",        {120,255,160,255}},
            {"B",      "Construir base/tanques", {120,200,255,255}},
            {"C",      "Forja de armas/armad.",  {255,200,100,255}},
            {"TAB/E",  "Loja de itens",          {255,230,120,255}},
            {"F2 F3 F4","Invocar aliados",        {120,255,160,255}},
            {"SHIFT+arr","Selecionar unidades",   {120,255,160,255}},
            {"Dir.",   "Mover unidades selec.",  {120,255,160,255}},
            {"J",      "Missoes",                {200,160,255,255}},
            {"L / K",  "Pontos / Evolucao",      {255,215,0,255}},
        };
        int n = (int)(sizeof(ctls)/sizeof(ctls[0]));
        int ch = 18 * n + 24;
        DrawPanel(cx, cy, cw, ch, C_cyan, 0.72f);
        DrawRectangle(cx, cy, 3, ch, ColorAlpha({0,235,255,255}, 0.85f));
        UiFont::draw("CONTROLES", cx + 8, cy + 6, 11, ColorAlpha(C_cyan, 0.9f));
        for (int i = 0; i < n; i++) {
            int ly = cy + 22 + i * 18;
            int kw = UiFont::measure(ctls[i].key, 11);
            DrawRectangle(cx + 8, ly - 1, kw + 10, 14, ColorAlpha(ctls[i].col, 0.22f));
            DrawRectangleLinesEx({(float)(cx+8), (float)(ly-1), (float)(kw+10), 14}, 1,
                                 ColorAlpha(ctls[i].col, 0.5f));
            UiFont::draw(ctls[i].key, cx + 13, ly, 11, ctls[i].col);
            UiFont::draw(ctls[i].label, cx + 78, ly, 10, ColorAlpha(WHITE, 0.78f));
        }
    }

    // ── CHARACTER PANEL (bottom-left) ─────────────────────────────────────────
    drawCharacterPanel();

    // ── SKILLS BAR (bottom center) — hidden when fullscreen overlay active ─────
    bool anyOverlay = showLevelUpScreen || showEvolutionScreen ||
                      shopSystem.open   || craftingSystem.open;
    if (!anyOverlay) {
        drawSkillsPanel();
    }

    // ── HACK TREE (skill tree de perks) ────────────────────────────────────────
    drawSkillTreePanel();

    // ── MINIMAP (bottom-right) — hidden when fullscreen overlay active ─────────
    if (!anyOverlay) {
        drawMinimap();
    }

    // ── Combat & system overlays (flashes, boss bar, tutorial, achievements) ───
    drawCombatOverlays();

    // ── Zone transition text ──────────────────────────────────────────────────
    drawZoneInfo();

    // ── Quest HUD (top-right, below top bar — only when no fullscreen overlay) ─
    if (!anyOverlay) {
        drawQuestHUD();
    }

    // ── Level Up announcement (banner compacto, LONG DO banner de zona/fase) ──
    // Positioned below the Safe Zone pill when active so they never overlap.
    if (player.leveledUp) {
        float a = std::min(player.levelUpTimer / 2.5f, 1.0f);
        char lvl[48]; snprintf(lvl, sizeof(lvl), "NIVEL %d ALCANCADO!", player.level);
        int fw = UiFont::measure(lvl, 20);
        int fw2 = player.lastPassive.empty() ? 0 : UiFont::measure(player.lastPassive.c_str(), 12);
        int bw = std::max(fw, fw2) + 36, bh = player.lastPassive.empty() ? 40 : 52;
        int bx = screenWidth/2 - bw/2;
        int by = (openWorldMode && inSafeZone(player.position)) ? 62 : 30;
        DrawPanel(bx, by, bw, bh, C_gold, 0.94f);
        UiFont::draw(lvl, bx + bw/2 - fw/2, by + (player.lastPassive.empty() ? 11 : 6), 20,
                 ColorAlpha(C_gold, a));
        if (!player.lastPassive.empty()) {
            UiFont::draw(player.lastPassive.c_str(), bx + bw/2 - fw2/2, by + 32, 12,
                     ColorAlpha({0,255,180,255}, a));
        }
    }

    // ── Open panels (fullscreen) ──────────────────────────────────────────────
    if (showInventory)  player.drawInventory();
    if (showEquipment)  player.drawEquipment();
    if (showQuestLog)   drawQuestLog();

    // ── NPC prompt ────────────────────────────────────────────────────────────
    if (nearNpcIndex >= 0 && !dialogOpen) {
        DrawPanel(screenWidth/2-110, screenHeight-52, 220, 36, C_gold, 0.88f);
        UiFont::draw("[E]  FALAR COM NPC",
                 screenWidth/2 - UiFont::measure("[E]  FALAR COM NPC",16)/2,
                 screenHeight-44, 16, C_gold);
    }
    if (dialogOpen && nearNpcIndex >= 0 && nearNpcIndex < (int)npcs.size()) {
        npcs[nearNpcIndex].showDialog(dialogLine);   // balão do diálogo (vale p/ 3D e 2D)
        UiFont::draw("[E] Continuar  [ESC] Fechar", 10, screenHeight - 36, 14,
                 ColorAlpha(WHITE, 0.7f));
    }

    // ── Chat Input Box ────────────────────────────────────────────────────────
    if (chatActive) {
        int boxW = 500, boxH = 36;
        int boxX = screenWidth/2 - boxW/2;
        int boxY = screenHeight - 120; // acima da barra de habilidades
        
        DrawPanel(boxX, boxY, boxW, boxH, C_cyan, 0.85f);
        UiFont::draw("CHAT:", boxX + 12, boxY + 11, 14, C_gold);
        UiFont::draw(chatInput.c_str(), boxX + 65, boxY + 11, 14, WHITE);
        
        // Cursor piscante
        float t = (float)GetTime();
        if (std::fmod(t, 0.8f) < 0.4f) {
            int cursorX = boxX + 65 + UiFont::measure(chatInput.c_str(), 14);
            DrawRectangle(cursorX + 2, boxY + 10, 2, 16, C_cyan);
        }
    }
}

void Game::drawCharacterPanel() const {
    Color C_cyan  = {0,235,255,255};
    Color C_green = {0,210,80, 255};
    Color C_gold  = {255,190,0,255};

    // Painel reorganizado — linhas bem separadas, SEM sobreposicao.
    bool hasPts = (pendingLevelUps > 0 || pendingEvolutions > 0 || player.skillPoints > 0);
    int panX = 8, panW = 322;
    int panH = hasPts ? 196 : 172;
    int panY = screenHeight - panH - 8;
    DrawPanel(panX, panY, panW, panH, C_cyan);

    int y = panY + 8;
    // ── Linha 1: NIVEL + dificuldade + creditos ──
    UiFont::draw(TextFormat("NIVEL %d", player.level), panX+8, y, 15, C_gold);
    {
        const DifficultySettings& diff = getDifficulty();
        int bx = panX + 8 + UiFont::measure("NIVEL 00", 15) + 10;
        int bw = UiFont::measure(diff.name, 11) + 10;
        DrawRectangle(bx, y-1, bw, 17, ColorAlpha(diff.labelColor, 0.20f));
        UiFont::draw(diff.name, bx+5, y+1, 11, ColorAlpha(diff.labelColor, 0.95f));
    }
    UiFont::draw(TextFormat("$ %d", player.credits), panX+panW - UiFont::measure(TextFormat("$ %d", player.credits),15) - 10, y, 15, C_gold);

    // ── Linha 2: DMG / DEF / VEL (linha propria) ──
    y += 22;
    UiFont::draw(TextFormat("DANO %.0f    DEF %.0f%%    VEL %.0f",
             player.getEffectiveDamage(), player.defense, player.speed),
             panX+8, y, 13, ColorAlpha(WHITE, 0.85f));

    // ── Linha 3: HP ──
    y += 22;
    {
        float pct = player.health / player.maxHealth;
        Color col = pct > 0.5f ? C_green : pct > 0.25f ? Color{255,180,0,255} : Color{220,30,30,255};
        UiFont::draw("HP", panX+8, y, 13, ColorAlpha(col, 0.9f));
        DrawBarH(panX+34, y, 280, 15, pct, col, ColorAlpha(BLACK, 0.5f));
        UiFont::draw(TextFormat("%d/%d", (int)player.health, (int)player.maxHealth),
                 panX+40, y+2, 12, ColorAlpha(WHITE, 0.95f));
        // Escudo/Sobrecarga como rotulo curto no fim da barra de HP
        if (player.isShielded())
            UiFont::draw("[BARREIRA]", panX+232, y+2, 11, Color{0,235,255,255});
        else if (player.isOverloaded())
            UiFont::draw("[SOBRECGA]", panX+232, y+2, 11, Color{255,150,0,255});
    }

    // ── Linha 4: XP ──
    y += 22;
    {
        float pct = (float)player.xp / player.xpToNextLevel;
        UiFont::draw("XP", panX+8, y, 13, Color{60,140,255,255});
        DrawBarH(panX+34, y, 280, 13, pct, Color{60,140,255,255}, ColorAlpha(BLACK,0.5f));
        UiFont::draw(TextFormat("%d / %d", player.xp, player.xpToNextLevel),
                 panX+40, y+1, 11, ColorAlpha(WHITE,0.85f));
    }

    // ── Linha 5 (opcional): pontos acumulados ──
    if (hasPts) {
        y += 22;
        float pulse = 0.6f + 0.4f * sinf((float)GetTime() * 6.0f);
        std::string txt;
        if (pendingLevelUps > 0)  txt += TextFormat("[L] %d ponto(s)  ", pendingLevelUps);
        if (pendingEvolutions > 0) txt += TextFormat("[K] %d evolucao", pendingEvolutions);
        if (player.skillPoints > 0) txt += TextFormat("[X] %d hack", player.skillPoints);
        DrawRectangle(panX+8, y-1, panW-16, 17, ColorAlpha(Color{90,60,0,255}, 0.5f * pulse));
        UiFont::draw(txt.c_str(), panX+12, y+1, 12, ColorAlpha(Color{255,215,0,255}, 0.6f+0.4f*pulse));
    }

    // ── Separador + equipamento ──
    y += 24;
    DrawLine(panX+8, y, panX+panW-8, y, ColorAlpha(C_cyan, 0.25f));
    y += 4;
    if (!player.equippedWeapon.isEmpty())
        UiFont::draw(TextFormat("Arma: %s", player.equippedWeapon.name.c_str()),
                 panX+8, y, 12, player.equippedWeapon.color);
    if (!player.equippedArmor.isEmpty())
        UiFont::draw(TextFormat("Armadura: %s", player.equippedArmor.name.c_str()),
                 panX+8, y+15, 12, player.equippedArmor.color);

    // ── Proxima passiva (rodape) ──
    const char* nextPassive = "";
    if      (player.level < 3)  nextPassive = "Prox: Lv3 Blindagem";
    else if (player.level < 5)  nextPassive = "Prox: Lv5 Nucleo de Combate";
    else if (player.level < 7)  nextPassive = "Prox: Lv7 Amplificador";
    else if (player.level < 10) nextPassive = "Prox: Lv10 Protocolo IRON-VIII";
    else if (player.level < 15) nextPassive = "Prox: Lv15 Executor Lendario";
    if (nextPassive[0] != '\0')
        UiFont::draw(nextPassive, panX+8, panY+panH-17, 11, ColorAlpha(C_gold, 0.7f));
}

void Game::drawObjectivesPanel() const {
    Color C_cyan = {0,235,255,255};
    Color C_gold = {255,190,0,255};
    Color C_red  = {220, 30, 30,255};

    int panX = screenWidth - 310, panY = 34, panW = 302, panH = 0;

    // Count active quests
    int activeCount = 0;
    for (const auto& q : quests) if (!q.completed) activeCount++;
    panH = 38 + activeCount * 50 + 30;
    if (panH < 80) panH = 80;

    DrawPanel(panX, panY, panW, panH, C_cyan);

    // Header
    UiFont::draw(TextFormat("OBJETIVOS  [CAP.%d]", storyChapter),
             panX+10, panY+6, 13, C_gold);
    DrawLine(panX+8, panY+22, panX+panW-8, panY+22, ColorAlpha(C_cyan, 0.3f));

    int dy = panY + 26;
    int shown = 0;
    for (const auto& q : quests) {
        if (q.completed) continue;
        // Quest title
        Color col = q.active ? Color{255,200,80,255} : ColorAlpha(WHITE, 0.5f);
        UiFont::draw(TextFormat("[%s] %s", q.active ? "ATIVO" : "INATIVO", q.title.c_str()),
                 panX+10, dy, 13, col);
        // Description
        UiFont::draw(q.description.c_str(), panX+14, dy+16, 11, ColorAlpha(WHITE, 0.6f));
        // Progress bar
        float pct = q.target > 0 ? (float)q.current / q.target : 0.0f;
        DrawBarH(panX+10, dy+30, panW-20, 8, pct,
                 {0,200,100,255}, ColorAlpha(BLACK,0.5f));
        UiFont::draw(q.getProgressText().c_str(), panX+14, dy+30, 10,
                 ColorAlpha(WHITE, 0.75f));
        dy += 52;
        if (++shown >= 4) break;
    }

    // Kills until boss
    if (!bossSpawned) {
        int killsNeeded = bossSpawnThreshold - enemiesKilled;
        if (killsNeeded > 0) {
            DrawLine(panX+8, dy, panX+panW-8, dy, ColorAlpha(C_red, 0.3f));
            UiFont::draw(TextFormat("BOSS em %d abates", killsNeeded),
                     panX+10, dy+4, 12, ColorAlpha(C_red, 0.85f));
        }
    } else {
        UiFont::draw(">> BOSS ATIVO! <<", panX+10, dy+4, 14, C_red);
    }
}

void Game::drawSkillsPanel() const {
    Color C_cyan  = {0, 210, 255, 255};

    const int count = (int)player.skills.size();
    if (count <= 0) return;

    // Cada poder tem IDENTIDADE propria: cor, icone procedural, estado vivo.
    static const Color POW_COLORS[6] = {
        {  0, 235, 255, 255 },   // 1 Laser       - cyan
        {255, 215,  60, 255 },   // 2 EMP         - ouro
        {255, 140,  30, 255 },   // 3 Granada     - laranja
        {255,  90,  50, 255 },   // 4 Sobrecarga  - vermelho
        { 70, 170, 255, 255 },   // 5 Barreira    - azul
        {  0, 220, 110, 255 }    // 6 Rajada      - verde
    };

    const int slotW = 92, slotH = 106, gap = 4;
    const int totalW = count * slotW + (count - 1) * gap;
    const int baseX  = screenWidth/2 - totalW/2;   // permanece EMBAIXO, no centro
    const int baseY  = screenHeight - slotH - 8;
    const float t    = (float)GetTime();

    // Fundo da barra — painel angular mais presente
    DrawRectangle(baseX-12, baseY-8, totalW+24, slotH+18, ColorAlpha({7,12,26,255}, 0.86f));
    DrawRectangle(baseX-12, baseY-8, 4, slotH+18, ColorAlpha(C_cyan, 0.85f));
    {
        int bb = 9;
        DrawLine(baseX-12+bb, baseY-8, baseX+totalW+12-bb, baseY-8, ColorAlpha(C_cyan, 0.4f));
        DrawLine(baseX-12+bb, baseY+slotH+10, baseX+totalW+12-bb, baseY+slotH+10, ColorAlpha(C_cyan, 0.4f));
        DrawLine(baseX-12, baseY-8+bb, baseX-12+bb, baseY-8, ColorAlpha(C_cyan, 0.7f));
        DrawLine(baseX+totalW+12-bb, baseY-8, baseX+totalW+12, baseY-8+bb, ColorAlpha(C_cyan, 0.7f));
        DrawLine(baseX-12, baseY+slotH+10-bb, baseX-12+bb, baseY+slotH+10, ColorAlpha(C_cyan, 0.6f));
        DrawLine(baseX+totalW+12-bb, baseY+slotH+10, baseX+totalW+12, baseY+slotH+10-bb, ColorAlpha(C_cyan, 0.5f));
    }

    for (int i = 0; i < count; ++i) {
        const Skill& s = player.skills[i];
        Color col = POW_COLORS[i % 6];
        const int sx = baseX + i * (slotW + gap);
        const bool ready = s.isReady();
        const float pul = 0.55f + 0.45f * sinf(t * 3.0f + i * 1.3f);

        // Corpo do slot
        DrawRectangle(sx, baseY, slotW, slotH, Color{11,18,34,255});
        DrawRectangle(sx+2, baseY+2, slotW-4, slotH-4, ColorAlpha(col, ready ? 0.05f : 0.015f));
        Color border = ready ? ColorAlpha(col, 0.55f + 0.45f * pul)
                             : ColorAlpha(WHITE, 0.18f);
        DrawRectangleLinesEx({(float)sx,(float)baseY,(float)slotW,(float)slotH}, 2, border);
        if (ready) {
            DrawLine(sx, baseY, sx+slotW, baseY, ColorAlpha(col, 0.9f * pul));
            DrawLine(sx, baseY+slotH, sx+slotW, baseY+slotH, ColorAlpha(col, 0.25f));
        }

        // Tecla (chip no canto)
        DrawRectangle(sx+4, baseY+4, 20, 16, ColorAlpha(col, 0.92f));
        UiFont::draw(TextFormat("%d", i+1), sx+9, baseY+5, 12, Color{6,10,20,255});

        // ── Icone PROCEDURAL (sem assets) ─────
        const float cx = sx + slotW/2.0f, cy = baseY + 34.0f;
        switch (i) {
        case 0: {   // LASER — projétil de energia
            DrawTriangle({cx, cy-11},{cx-7, cy+9},{cx+7, cy+9}, col);
            DrawTriangle({cx-2.5f, cy-2},{cx-5.5f, cy+6},{cx+5.5f, cy+6}, ColorAlpha(WHITE, 0.55f));
            DrawLineV({cx, cy+11},{cx, cy+19}, ColorAlpha(col, 0.5f));
        } break;
        case 1: {   // EMP — pulso concêntrico
            DrawRing({cx, cy}, 11, 14, 0, 360, 30, ColorAlpha(col, 0.85f));
            DrawCircle((int)cx, (int)cy, 4, ColorAlpha(col, 0.9f));
            DrawRing({cx, cy}, 4, 6, 0, 360, 20, ColorAlpha(WHITE, 0.45f));
        } break;
        case 2: {   // GRANADA — esfera com pavio aceso
            DrawCircle((int)(cx), (int)(cy+1), 10, col);
            DrawCircleSector({cx, cy+1}, 10, 30, 90, 14, ColorAlpha(WHITE, 0.35f));
            DrawLineV({cx, cy-9},{cx+7, cy-14},{255,230,150,255});
            DrawCircle((int)(cx+8), (int)(cy-15), 2.3f, {255,245,200,255});
        } break;
        case 3: {   // SOBRECARGA — raio em zigue-zague
            DrawTriangle({cx-5, cy-12},{cx+3, cy-12},{cx-2, cy+2}, col);
            DrawTriangle({cx+6, cy-3},{cx-2, cy+2},{cx+3, cy+12}, ColorAlpha({255,200,140,255}, 0.95f));
            DrawLineV({cx-8, cy},{cx+8, cy}, ColorAlpha({255,220,160,255}, 0.6f));
        } break;
        case 4: {   // BARREIRA — escudo hexagonal
            DrawPoly({cx, cy}, 6, 13, 90.0f, ColorAlpha(col, 0.35f));
            DrawPolyLines({cx, cy}, 6, 13, 90.0f, ColorAlpha(col, 0.95f));
            DrawTriangle({cx-6, cy+7},{cx+6, cy+7},{cx, cy-6}, col);
        } break;
        case 5: {   // RAJADA — leque de projéteis
            for (int k = -1; k <= 1; ++k) {
                float a = -PI/2.0f + k * 0.34f;
                Vector2 tip = { cx + cosf(a)*15, cy + sinf(a)*15 };
                Vector2 p1  = { cx + cosf(a-0.14f)*7, cy + sinf(a-0.14f)*7 };
                Vector2 p2  = { cx + cosf(a+0.14f)*7, cy + sinf(a+0.14f)*7 };
                DrawTriangle(tip, p1, p2, k == 0 ? col : ColorAlpha(col, 0.6f));
            }
        } break;
        default: break;
        }

        // Nome
        int nw = UiFont::measure(s.name.c_str(), 11);
        UiFont::draw(s.name.c_str(), sx + slotW/2 - nw/2, baseY + 58, 11,
                 ready ? ColorAlpha(WHITE, 0.95f) : ColorAlpha(WHITE, 0.65f));

        // Estado
        if (ready) {
            int tw = UiFont::measure("PRONTO", 10);
            UiFont::draw("PRONTO", sx + slotW/2 - tw/2, baseY + 74, 10, ColorAlpha(col, 0.9f));
            DrawRectangle(sx+2, baseY+slotH-4, slotW-4, 4, ColorAlpha(col, 0.35f + 0.4f*pul));
        } else {
            // Overlay descendo (lê como "carregando") ANTES dos textos
            float cd = s.cooldownPercent();
            DrawRectangle(sx, baseY, slotW, (int)(slotH * cd), ColorAlpha(BLACK, 0.58f));
            Color warm = ColorAlpha({255,150,40,255}, 0.9f);
            std::string cds = TextFormat("%.1fs", s.currentCooldown);
            int tw = UiFont::measure(cds.c_str(), 10);
            UiFont::draw(cds.c_str(), sx + slotW/2 - tw/2, baseY + 74, 10, warm);
            DrawBarH(sx+2, baseY+slotH-6, slotW-4, 4, 1.0f - cd,
                     {80,150,255,255}, ColorAlpha(BLACK, 0.6f));
        }

        // Dano (quando relevante)
        if (s.damage > 0)
            UiFont::draw(TextFormat("DMG %.0f", s.damage), sx+4, baseY + slotH - 17, 9,
                     ColorAlpha({255,120,120,255}, 0.75f));
    }

    // Dash cooldown / Perfect Dodge badge right next to the skills bar
    {
        const int dx = baseX + totalW + 20;
        const int dy = baseY + 18;
        bool ready = (player.dashCooldown <= 0.0f && player.dashTimer <= 0.0f);
        bool buff  = (player.perfectDodgeBuffTimer > 0.0f);
        Color bc = buff ? Color{255, 220, 60, 255} : (ready ? C_cyan : ColorAlpha(WHITE, 0.35f));
        DrawPanel(dx, dy, 68, 66, bc, 0.86f);
        UiFont::draw(Loc::tr("hud.dash", "DASH"), dx + 12, dy + 8, 11, bc);
        UiFont::draw("CTRL", dx + 16, dy + 25, 10, ColorAlpha(WHITE, 0.75f));
        if (ready) UiFont::draw(Loc::tr("hud.ready", "PRONTO"), dx + 10, dy + 44, 10, bc);
        else       UiFont::draw(TextFormat("%.1fs", player.dashCooldown), dx + 18, dy + 44, 10, Color{255, 160, 60, 255});
    }
}

void Game::drawZoneInfo() const {
    ZoneInfo info = getZoneInfo(currentZone);
    // Zone name is shown in the top-bar left ("CAP.X | ZoneName") — no duplicate here.

    if (zoneNameTimer > 0.0f) {
        float alpha = std::min(zoneNameTimer, 1.0f);
        Color c = ColorAlpha(info.portalColor, alpha);
        UiFont::draw(info.name.c_str(), screenWidth/2 - UiFont::measure(info.name.c_str(), 40)/2 + 2,
                 screenHeight/2 - 38, 40, ColorAlpha(BLACK, alpha * 0.7f));
        UiFont::draw(info.name.c_str(), screenWidth/2 - UiFont::measure(info.name.c_str(), 40)/2,
                 screenHeight/2 - 40, 40, c);
        UiFont::draw(info.description.c_str(),
                 screenWidth/2 - UiFont::measure(info.description.c_str(), 20)/2 + 1,
                 screenHeight/2 + 11, 20, ColorAlpha(BLACK, alpha * 0.7f));
        UiFont::draw(info.description.c_str(),
                 screenWidth/2 - UiFont::measure(info.description.c_str(), 20)/2,
                 screenHeight/2 + 10, 20, ColorAlpha(WHITE, alpha));
    }
}

void Game::drawQuestHUD() const {
    // Always-visible active mission panel — top-right corner
    Color C_gold  = {255,200,0,255};
    Color C_cyan  = {0,235,255,255};
    Color C_green = {0,220,100,255};

    // Count active non-completed quests
    int panW = 260, rowH = 52;
    int count = 0;
    for (const auto& q : quests) if (q.active && !q.completed) ++count;
    if (count == 0) {
        // Nothing active: tiny label below top bar
        int lx = screenWidth - 120, ly = 32;
        DrawRectangle(lx, ly, 112, 18, ColorAlpha(BLACK, 0.7f));
        UiFont::draw("[J] MISSOES", lx + 6, ly + 2, 12, ColorAlpha(C_gold, 0.7f));
        return;
    }
    int show = std::min(count, 3);
    int panH = 22 + show * rowH + 6;
    // py=70: starts below the top bar (0–26) + gap — no overlap with hint text
    // py=102: abaixo do HUD de AMEACA/mutador (y=56, ate 40px de altura). Com 70
    // o painel nascia POR BAIXO dele e os dois textos se sobrepunham na tela.
    int px = screenWidth - panW - 8, py = 102;

    // Panel background (angular)
    DrawPanel(px, py, panW, panH, C_gold, 0.82f);
    DrawRectangle(px, py, 3, panH, ColorAlpha(C_gold, 0.85f));

    // Header
    UiFont::draw(Loc::tr("hud.quests", "MISSÕES ATIVAS [J]"), px + 8, py + 4, 12, ColorAlpha(C_gold, 0.95f));
    DrawLine(px + 4, py + 18, px + panW - 4, py + 18, ColorAlpha(C_gold, 0.3f));

    int ry = py + 22;
    int drawn = 0;
    for (const auto& q : quests) {
        if (!q.active || q.completed) continue;
        if (drawn >= 3) break;

        // Title
        UiFont::draw(q.title.c_str(), px + 8, ry, 13, C_cyan);

        // Progress bar
        float pct = (q.target > 0) ? std::min(1.0f, (float)q.current / q.target) : 0.0f;
        DrawRectangle(px + 8, ry + 16, panW - 16, 8, ColorAlpha(BLACK, 0.6f));
        DrawRectangle(px + 8, ry + 16, (int)((panW - 16) * pct), 8,
                      pct >= 1.0f ? C_green : C_gold);
        DrawRectangleLinesEx({(float)(px+8),(float)(ry+16),(float)(panW-16),8}, 1,
                             ColorAlpha(WHITE, 0.2f));

        // Progress text + NPC
        // por VALOR: getProgressText() devolve std::string, entao o .c_str() de um
        // temporario ja estava liberado quando o DrawText lia (texto virava lixo).
        std::string prog = q.getProgressText();
        UiFont::draw(prog.c_str(), px + 8,  ry + 27, 11, ColorAlpha(WHITE, 0.85f));
        UiFont::draw(q.npcOwner.c_str(), px + panW - UiFont::measure(q.npcOwner.c_str(),10) - 6,
                 ry + 27, 10, ColorAlpha(C_cyan, 0.7f));

        // Reward hint
        UiFont::draw(TextFormat("+%dHP  +%dXP", (int)q.rewardHP, q.rewardXP),
                 px + 8, ry + 39, 10, ColorAlpha(C_green, 0.75f));

        ry += rowH;
        ++drawn;
    }
}

void Game::drawQuestLog() const {
    const int x = 340, y = 120, w = 580, rowH = 58, visibleRows = 6;
    const int totalRows = (int)quests.size();
    const int maxScroll = std::max(0, totalRows - visibleRows);
    const int scroll = std::max(0, std::min(questLogScroll, maxScroll));
    const int panelH = 44 + visibleRows * rowH + 22;

    DrawPanel(x - 10, y - 10, w, panelH, {255,200,0,255}, 0.92f);
    DrawRectangle(x - 10, y - 10, 3, panelH, ColorAlpha({255,200,0,255}, 0.85f));
    UiFont::draw("DIARIO DE MISSOES [J]:", x, y, 18, {255,215,40,255});
    if (totalRows > visibleRows) {
        UiFont::draw(TextFormat("%d-%d / %d  [Scroll/Setas]",
                 scroll + 1, std::min(totalRows, scroll + visibleRows), totalRows),
                 x + w - 210, y + 4, 12, ColorAlpha(WHITE, 0.7f));
    }

    const int listY = y + 28;
    const int listH = visibleRows * rowH;
    BeginScissorMode(x - 4, listY, w - 12, listH);
    int dy = 0;
    for (int i = scroll; i < totalRows && i < scroll + visibleRows; ++i) {
        const auto& q = quests[i];
        Color col = q.completed ? GREEN : (q.active ? YELLOW : DARKGRAY);
        const char* status = q.completed ? "[CONCLUIDA]" : "[ATIVA]";
        UiFont::draw(TextFormat("%s %s", status, q.title.c_str()), x, listY + dy, 15, col);
        std::string prog = q.getProgressText();
        UiFont::draw(TextFormat("  %s  %s", q.description.c_str(), prog.c_str()),
                 x, listY + dy + 18, 13, WHITE);
        if (!q.rewardEquip.isEmpty()) {
            UiFont::draw(TextFormat("  Recomp: %s +%dHP +%dXP",
                     q.rewardEquip.name.c_str(), (int)q.rewardHP, q.rewardXP),
                     x, listY + dy + 35, 12, q.rewardEquip.color);
        } else {
            UiFont::draw(TextFormat("  Recomp: +%dHP +%dXP", (int)q.rewardHP, q.rewardXP),
                     x, listY + dy + 35, 12, ColorAlpha({0,220,100,255}, 0.85f));
        }
        dy += rowH;
    }
    EndScissorMode();
    UiFont::draw("[J/ESC] Fechar", x, listY + listH + 4, 11, ColorAlpha(WHITE, 0.6f));
}

void Game::drawMinimap() const {
    // ── Minimap — bottom-right, above skills bar ──────────────────────────────
    //   Skills bar is at screenHeight - 92 → minimap sits just above it
    int mapW = 160;
    int mapH = 130;
    int mapX = screenWidth - mapW - 8;
    int mapY = screenHeight - mapH - 100;  // above skills panel

    // Janela do radar em UNIDADES DE MUNDO. Em mundo aberto o minimapa mostra SÓ
    // a FASE ATUAL (o círculo de owPhaseRadius ao redor do centro da base), nunca
    // o mapa global inteiro — antes a escala usava o mundo todo (OW_ZONE) e os
    // blips espremiam num canto, deixando o radar inútil.
    float worldW = (float)(tilemap.width  * Tilemap::tileSize);
    float worldH = (float)(tilemap.height * Tilemap::tileSize);
    float vx0, vy0, vx1, vy1;
    bool  owFocus = openWorldMode;
    if (owFocus) {
        // Mundo aberto e um DISCO de owPhaseRadius ao redor da base; a janela do
        // radar e esse disco com folga para o portal. Sem clamp em worldW/H: o cenario
        // e infinito e a fase agora cresce (raio 5200..7800) para alem dos 7680u de
        // antigamente — o texto/elipse central viajavam para fora do painel.
        float half = owPhaseRadius * 1.06f + 20.0f;   // folga p/ o portal na borda
        vx0 = safeZoneCenter.x - half; vx1 = safeZoneCenter.x + half;
        vy0 = safeZoneCenter.y - half; vy1 = safeZoneCenter.y + half;
    } else {
        vx0 = 0; vy0 = 0; vx1 = worldW; vy1 = worldH;
    }
    float scaleX = mapW / (vx1 - vx0);
    float scaleY = mapH / (vy1 - vy0);
    auto mx = [&](float p) { return (int)((p - vx0) * scaleX); };   // mundo -> px (relativo a mapX)
    auto my = [&](float p) { return (int)((p - vy0) * scaleY); };

    // Panel background with cyberpunk border
    DrawPanel(mapX - 2, mapY - 14, mapW + 4, mapH + 16, {0,235,255,255}, 0.85f);
    DrawRectangle(mapX - 2, mapY - 14, mapW + 4, 2, ColorAlpha({0,235,255,255}, 0.7f));
    // Title chip
    DrawRectangle(mapX, mapY - 12, 54, 13, ColorAlpha({0,235,255,255}, 0.25f));
    DrawRectangleLinesEx({(float)mapX, (float)(mapY-12), 54.f, 13.f}, 1,
                         ColorAlpha({0,235,255,255}, 0.6f));
    UiFont::draw("RADAR", mapX + 4, mapY - 11, 10, ColorAlpha({0,235,255,255}, 0.95f));

    // Clipping region background
    DrawRectangle(mapX, mapY, mapW, mapH, ColorAlpha({5,10,20,255}, 0.9f));
    BeginScissorMode(mapX, mapY, mapW, mapH);

    // Em mundo aberto: realce da área jogável = o disco da FASE ATUAL no centro
    // do radar, com a zona segura marcada por dentro.
    if (owFocus) {
        DrawRectangle(mapX, mapY, mapW, mapH, ColorAlpha({0,140,220,255}, 0.16f));
        DrawEllipseLines(mapX + mapW / 2, mapY + mapH / 2, mapW * 0.5f, mapH * 0.5f,
                         ColorAlpha({0,235,255,255}, 0.55f));
        DrawEllipseLines(mapX + mapW / 2, mapY + mapH / 2, mapW * 0.5f - 2, mapH * 0.5f - 2,
                         ColorAlpha({255,200,90,255}, 0.18f));
        float zrX = safeZoneRadius * scaleX, zrY = safeZoneRadius * scaleY;
        if (zrX > 4.0f && zrY > 4.0f)
            DrawEllipseLines(mapX + mx(safeZoneCenter.x), mapY + my(safeZoneCenter.y),
                             zrX, zrY, ColorAlpha(GREEN, 0.35f));
    }

    // Fronteiras da região que cruzam a janela da fase (orientação no mundo);
    // em mapa fechado não há regiões, então o overlay só existe em mundo aberto.
    if (owFocus) {
        // Fronteiras das REGIOES (grid dinamico centrado na base) que cruzam a
        // janela da fase — nao mais a grade fixa 3x3 do tilemap antigo.
        for (const auto& r : worldRegions) {
            float lx = r.bounds.x;
            if (lx > vx0 && lx < vx1) {
                int ll = mapX + mx(lx);
                DrawLine(ll, mapY, ll, mapY + mapH, ColorAlpha({0,235,255,255}, 0.10f));
            }
            float ly = r.bounds.y;
            if (ly > vy0 && ly < vy1) {
                int l2 = mapY + my(ly);
                DrawLine(mapX, l2, mapX + mapW, l2, ColorAlpha({0,235,255,255}, 0.10f));
            }
        }
        UiFont::draw(TextFormat("FASE %d", owPhase + 1), mapX + 60, mapY - 11, 10,
                 ColorAlpha({0,235,255,255}, 0.9f));
    }

    // Grid lines (faint)
    for (int gx = 0; gx <= 4; ++gx) {
        int lx = mapX + gx * mapW / 4;
        DrawLine(lx, mapY, lx, mapY + mapH, ColorAlpha({0,235,255,255}, 0.08f));
    }
    for (int gy = 0; gy <= 4; ++gy) {
        int ly = mapY + gy * mapH / 4;
        DrawLine(mapX, ly, mapX + mapW, ly, ColorAlpha({0,235,255,255}, 0.08f));
    }

    // Portals on minimap
    for (const auto& portal : tilemap.portals) {
        int px = mapX + mx(portal.position.x);
        int py = mapY + my(portal.position.y);
        DrawCircle(px, py, 4, portal.color);
        DrawCircleLines(px, py, 6, ColorAlpha(portal.color, 0.4f));
    }

    // Portal de FASE aberto: blip pulsante no radar. O HUD manda "seguir o
    // marcador" — sem isto nao existia marcador nenhum.
    if (openWorldMode && owPortalOpen) {
        int px = mapX + mx(owPortalPos.x);
        int py = mapY + my(owPortalPos.y);
        float pulse = 0.55f + 0.45f * std::sin((float)GetTime() * 5.0f);
        DrawCircle(px, py, 5, ColorAlpha(Color{0,255,180,255}, pulse));
        DrawCircleLines(px, py, 8, ColorAlpha(Color{0,255,180,255}, 0.5f));
    }

    // Active open-world event blip on radar
    if (openWorldMode && worldEvents.current.active) {
        int ex = mapX + mx(worldEvents.current.position.x);
        int ey = mapY + my(worldEvents.current.position.y);
        float pulse = 0.55f + 0.45f * std::sin((float)GetTime() * 7.0f);
        Color ec = (worldEvents.current.type == WorldEventType::HackTerminal) ? Color{0, 235, 255, 255}
                 : (worldEvents.current.type == WorldEventType::KronosConvoy) ? Color{255, 160, 40, 255}
                                                                              : Color{255, 215, 60, 255};
        DrawCircle(ex, ey, 4, ColorAlpha(ec, pulse));
        DrawCircleLines(ex, ey, 7, ColorAlpha(ec, 0.85f));
    }

    // NPCs
    for (const auto& npc : npcs) {
        DrawCircle(mapX + mx(npc.position.x),
                   mapY + my(npc.position.y), 3, BLUE);
    }

    // Construcoes do jogador (quadrados coloridos por tipo — saber onde estao)
    for (const auto& b : buildingSystem.buildings) {
        if (!b.active) continue;
        Color bc;
        switch (b.type) {
            case BuildingType::Ark:          bc = Color{0,255,200,255};  break;
            case BuildingType::House:        bc = Color{255,210,120,255};break;
            case BuildingType::Barracks:     bc = Color{120,200,255,255};break;
            case BuildingType::TankFactory:  bc = Color{255,140,0,255};  break;
            case BuildingType::Turret:       bc = Color{255,70,70,255};  break;
            case BuildingType::ResourceNode: bc = Color{180,255,120,255};break;
            case BuildingType::MedBay:       bc = Color{255,120,200,255};break;
            default:                         bc = Color{200,200,200,255};break;
        }
        int bx = mapX + mx(b.position.x);
        int by = mapY + my(b.position.y);
        DrawRectangle(bx - 2, by - 2, 5, 5, bc);
        DrawRectangleLines(bx - 2, by - 2, 5, 5, ColorAlpha(WHITE, 0.5f));
    }

    // Enemies (color-coded by type)
    for (const auto& enemy : enemies) {
        Color col = (enemy.type == EnemyType::Boss)    ? ORANGE   :
                    (enemy.isElite)                    ? YELLOW   :
                    (enemy.type == EnemyType::MorphX)   ? Color{0,255,255,255} :
                    (enemy.type == EnemyType::HunterDrone) ? SKYBLUE  :
                    (enemy.type == EnemyType::Kamikaze)? Color{255,80,0,255} : RED;
        int ex = mapX + mx(enemy.position.x);
        int ey = mapY + my(enemy.position.y);
        DrawCircle(ex, ey, enemy.isElite ? 4.0f : 3.0f, col);
    }

    // Viewport rectangle (what the camera sees)
    {
        float vw = (float)screenWidth  / camera.zoom * scaleX;
        float vh = (float)screenHeight / camera.zoom * scaleY;
        float vx = mapX + mx(camera.target.x) - (float)screenWidth  / (2.0f * camera.zoom) * scaleX;
        float vy = mapY + my(camera.target.y) - (float)screenHeight / (2.0f * camera.zoom) * scaleY;
        DrawRectangleLines((int)vx, (int)vy, (int)vw, (int)vh,
                           ColorAlpha({0,255,150,255}, 0.35f));
    }

    // Player (bright green, 5px)
    {
        int ppx = mapX + mx(player.position.x);
        int ppy = mapY + my(player.position.y);
        DrawCircle(ppx, ppy, 5, GREEN);
        DrawCircleLines(ppx, ppy, 8, ColorAlpha(GREEN, 0.4f));
    }
    EndScissorMode();

    DrawRectangleLines(mapX, mapY, mapW, mapH, ColorAlpha({0,235,255,255}, 0.4f));
    {
        Color ct = ColorAlpha({0,235,255,255}, 0.9f);
        DrawLine(mapX, mapY+4, mapX, mapY+8, ct);
        DrawLine(mapX, mapY, mapX+4, mapY, ct);
        DrawLine(mapX+mapW, mapY+4, mapX+mapW, mapY+8, ct);
        DrawLine(mapX+mapW-4, mapY, mapX+mapW, mapY, ct);
        DrawLine(mapX, mapY+mapH-4, mapX, mapY+mapH-8, ct);
        DrawLine(mapX, mapY+mapH, mapX+4, mapY+mapH, ct);
        DrawLine(mapX+mapW, mapY+mapH-4, mapX+mapW, mapY+mapH-8, ct);
        DrawLine(mapX+mapW-4, mapY+mapH, mapX+mapW, mapY+mapH, ct);
    }
}

void Game::drawCombatOverlays() const {
    bool anyOverlay = showLevelUpScreen || showEvolutionScreen ||
                      shopSystem.open   || craftingSystem.open;
    float margin = 28.0f;
    float sw = (float)screenWidth;
    float sh = (float)screenHeight;

    if (!anyOverlay) {
        // ── Screen-edge indicators for off-screen enemies ──────────────────────
    for (const auto& enemy : enemies) {
        // Convert world pos to screen space
        Vector2 screenPos = GetWorldToScreen2D(enemy.position, camera);
        bool offScreen = (screenPos.x < -20 || screenPos.x > sw + 20 ||
                          screenPos.y < -20 || screenPos.y > sh + 20);
        if (!offScreen) continue;

        // Direction from screen center to enemy screen pos
        float dx = screenPos.x - sw * 0.5f;
        float dy = screenPos.y - sh * 0.5f;
        float len = std::sqrt(dx*dx + dy*dy);
        if (len < 0.001f) continue;
        dx /= len; dy /= len;

        // Clamp arrow to screen edge
        float tx = sw * 0.5f + dx * (sw * 0.5f - margin);
        float ty = sh * 0.5f + dy * (sh * 0.5f - margin);

        // Clamp to bounds
        if (tx < margin)      tx = margin;
        if (tx > sw - margin) tx = sw - margin;
        if (ty < margin)      ty = margin;
        if (ty > sh - margin) ty = sh - margin;

        Color arrowCol = (enemy.type == EnemyType::Boss)   ? ORANGE :
                         (enemy.isElite)                   ? YELLOW :
                         (enemy.type == EnemyType::Kamikaze) ? Color{255,80,0,255} :
                                                             Color{220,50,50,255};

        // Draw a small arrow triangle
        float aLen = 12.0f, aW = 7.0f;
        Vector2 tip  = {tx + dx*aLen, ty + dy*aLen};
        Vector2 perp = {-dy, dx};
        Vector2 b1   = {tx + perp.x*aW, ty + perp.y*aW};
        Vector2 b2   = {tx - perp.x*aW, ty - perp.y*aW};
        DrawTriangle(tip, b2, b1, ColorAlpha(arrowCol, 0.85f));
        DrawTriangleLines(tip, b2, b1, ColorAlpha(WHITE, 0.35f));
    }

    // ── Marcador do portal de FASE: seta na borda apontando para owPortalPos ──
    // (mesmo esquema dos indicadores de inimigo fora da tela; dentro da tela,
    //  um anel pulsante sobre o portal). E o "marcador" que o HUD manda seguir.
    if (openWorldMode && owPortalOpen) {
        Vector2 screenPos = GetWorldToScreen2D(owPortalPos, camera);
        bool offScreen = (screenPos.x < -20 || screenPos.x > sw + 20 ||
                          screenPos.y < -20 || screenPos.y > sh + 20);
        float pulse = 0.55f + 0.45f * std::sin((float)GetTime() * 5.0f);
        Color portalCol = Color{0,255,180,255};
        if (offScreen) {
            float dx = screenPos.x - sw * 0.5f;
            float dy = screenPos.y - sh * 0.5f;
            float len = std::sqrt(dx*dx + dy*dy);
            if (len > 0.001f) {
                dx /= len; dy /= len;
                float tx = sw * 0.5f + dx * (sw * 0.5f - margin);
                float ty = sh * 0.5f + dy * (sh * 0.5f - margin);
                if (tx < margin)      tx = margin;
                if (tx > sw - margin) tx = sw - margin;
                if (ty < margin)      ty = margin;
                if (ty > sh - margin) ty = sh - margin;
                float aLen = 14.0f, aW = 9.0f;
                Vector2 tip  = {tx + dx*aLen, ty + dy*aLen};
                Vector2 perp = {-dy, dx};
                Vector2 b1   = {tx + perp.x*aW, ty + perp.y*aW};
                Vector2 b2   = {tx - perp.x*aW, ty - perp.y*aW};
                DrawTriangle(tip, b2, b1, ColorAlpha(portalCol, pulse));
                DrawTriangleLines(tip, b2, b1, ColorAlpha(WHITE, 0.5f));
                // Rotulo inconfundivel: nao se confunde com os indicadores de inimigo.
                int lw = UiFont::measure("PORTAL", 11);
                float lx = tx - dx * (aLen + 6.0f) - lw * 0.5f;
                float ly = ty - dy * (aLen + 6.0f) - 6.0f;
                UiFont::draw("PORTAL", (int)lx, (int)ly, 11, ColorAlpha(portalCol, pulse));
            }
        } else {
            // portal visivel: anel pulsante sobre ele (nao depende de zoom)
            DrawCircleLines((int)screenPos.x, (int)screenPos.y, 16.0f + pulse * 4.0f,
                            ColorAlpha(portalCol, 0.9f));
            DrawCircle((int)screenPos.x, (int)screenPos.y, 4, ColorAlpha(portalCol, pulse));
            UiFont::draw("PORTAL", (int)screenPos.x - UiFont::measure("PORTAL", 11) / 2,
                     (int)screenPos.y - 30, 11, ColorAlpha(portalCol, pulse));
        }
    }

    // ── Barras de HP dos inimigos (2D sobre a projecao 3D, tipo ARPG) ─────────
    for (const auto& e : enemies) {
        if (e.isDead()) continue;
        bool always = e.isBoss() || e.isElite;
        if (!always && e.health >= e.maxHealth) continue;
        if (Vector2Distance(e.position, camera.target) > 900.0f) continue;
        float hgt = always ? 88.0f : 58.0f;   // acima da cabeca do voxel
        Vector2 sp = GetWorldToScreenEx({e.position.x, hgt, e.position.y},
                                        camera3D, screenWidth, screenHeight);
        if (sp.x < -70 || sp.x > screenWidth + 70 ||
            sp.y < -70 || sp.y > screenHeight + 70) continue;
        float pct = e.maxHealth > 0.0f
            ? std::max(0.0f, std::min(1.0f, e.health / e.maxHealth)) : 0.0f;
        int bw = always ? 50 : 40;
        int bx = (int)sp.x - bw/2, by = (int)sp.y - (always ? 9 : 7);
        Color c = pct > 0.5f ? Color{0, 220, 90, 255}
                : pct > 0.25f ? Color{255, 190, 60, 255}
                              : Color{235, 60, 40, 255};
        DrawRectangle(bx, by, bw, 6, ColorAlpha(BLACK, 0.62f));
        DrawRectangle(bx + 1, by + 1, (int)((bw - 2) * pct), 4, c);
        if (e.hitFlashTimer > 0.0f)
            DrawRectangle(bx + 1, by + 1, (int)((bw - 2) * pct), 4,
                          ColorAlpha(WHITE, e.hitFlashTimer));
        DrawRectangleLinesEx({(float)bx, (float)by, (float)bw, 6.0f}, 1,
                             ColorAlpha(WHITE, always ? 0.5f : 0.28f));
    }

    // ── Retículo de mira + LOCK do aim assist ────────────────────────────────
    //    4 ticks ao redor do cursor (sem esconder o cursor do sistema). Com o
    //    inimigo grudado pela assistência, o cursor fica vermelho, um anel de
    //    lock pulsa sobre o alvo e uma linha fina liga um ao outro.
    {
        Vector2 ms = virtualizeMousePos(GetMousePosition());
        float t3 = (float)GetTime();
        bool locked = (hudAimLock.x >= 0.0f);
        Color rcl = locked ? Color{255, 90, 70, 255} : Color{0,235,255,255};
        const int ofs = 10;
        float ta = locked ? 0.9f : 0.36f;
        DrawLine((int)ms.x - ofs, (int)ms.y, (int)ms.x - 4, (int)ms.y, ColorAlpha(rcl, ta));
        DrawLine((int)ms.x + 4, (int)ms.y, (int)ms.x + ofs, (int)ms.y, ColorAlpha(rcl, ta));
        DrawLine((int)ms.x, (int)ms.y - ofs, (int)ms.x, (int)ms.y - 4, ColorAlpha(rcl, ta));
        DrawLine((int)ms.x, (int)ms.y + 4, (int)ms.x, (int)ms.y + ofs, ColorAlpha(rcl, ta));
        if (locked) {
            Vector2 lk = GetWorldToScreenEx({hudAimLock.x, 40.0f, hudAimLock.y},
                                            camera3D, screenWidth, screenHeight);
            if (lk.x > -60 && lk.x < screenWidth + 60 && lk.y > -60 && lk.y < screenHeight + 60) {
                float pulse = 0.6f + 0.4f * std::sin(t3 * 9.0f);
                float rad = 15.0f + 3.0f * pulse;
                DrawLineEx(ms, lk, 1.2f, ColorAlpha({255,180,60,255}, 0.30f));
                DrawCircleLines((int)lk.x, (int)lk.y, rad, ColorAlpha(rcl, 0.55f + 0.45f * pulse));
                DrawCircleLines((int)lk.x, (int)lk.y, rad * 0.55f, ColorAlpha(rcl, 0.30f));
                for (int k4 = 0; k4 < 4; ++k4) {
                    float a = t3 * 3.0f + k4 * 1.5708f;
                    float ex = rad + 7.0f * pulse + 2.0f;
                    DrawLineEx({ lk.x + cosf(a) * rad, lk.y + sinf(a) * rad },
                               { lk.x + cosf(a) * ex,  lk.y + sinf(a) * ex },
                               2.0f, ColorAlpha(rcl, 0.9f));
                }
            }
        }
    }
    } // end if (!anyOverlay)
    const Enemy* boss = nullptr;
    for (const auto& e : enemies) {
        if ((e.isBoss() || e.isFinalBoss) && !e.isDead()) { boss = &e; break; }
    }
    if (boss) {
        auto bossName = [](EnemyType t) -> const char* {
            switch (t) {
                case EnemyType::Boss:            return "COMANDANTE KRONOS";
                case EnemyType::AlienBoss:       return "MATRIARCA XENON";
                case EnemyType::OmegaBoss:       return "ALFA-OMEGA";
                case EnemyType::PoltergeistBoss: return "ESPECTRO POLTER";
                case EnemyType::ZombieLord:      return "SENHOR ZUMBI";
                case EnemyType::VoidColossus:    return "COLOSSO DO VAZIO";
                case EnemyType::FrostWyrm:       return "VERME GLACIAL";
                case EnemyType::InfernoHerald:   return "ARAUTO DO INFERNO";
                case EnemyType::VolcanicTitan:   return "TITAN VULCANICO";
                case EnemyType::Leviathan:       return "NUCLEO KRONOS";
                case EnemyType::Archon:          return "ARCHON DIMENSION ZERO";
                default:                         return "COMANDANTE";
            }
        };

        int bw = 560, bh = 16;
        int bx = screenWidth/2 - bw/2, by = 112;
        float hpPct = boss->maxHealth > 0.0f ? boss->health / boss->maxHealth : 0.0f;
        hpPct = std::max(0.0f, std::min(1.0f, hpPct));
        float pulse = (hpPct < 0.30f)
            ? 0.55f + 0.45f * std::sin((float)GetTime() * 8.0f)
            : 1.0f;
        Color barFill = hpPct  > 0.55f ? Color{255, 70, 70, 255} :
                        hpPct  > 0.25f ? Color{255, 190, 60, 255} :
                                         Color{255, 250, 60, 255};

        DrawPanel(bx - 8, by - 22, bw + 16, bh + 28, ColorAlpha(barFill, 0.65f), 0.94f);
        DrawRectangle(bx, by, bw, bh, ColorAlpha({4,6,14,255}, 0.92f));
        DrawRectangle(bx, by, (int)(bw * hpPct), bh, ColorAlpha(barFill, 0.95f));
        DrawRectangle(bx, by, (int)(bw * hpPct), bh/3, ColorAlpha(WHITE, 0.12f));
        // ticks a cada 10%
        for (int k = 1; k < 10; ++k)
            DrawLine(bx + bw * k / 10, by, bx + bw * k / 10, by + bh,
                     ColorAlpha({0,0,0,255}, 0.55f));
        DrawRectangleLinesEx({(float)bx,(float)by,(float)bw,(float)bh}, 1.5f,
                             ColorAlpha(barFill, pulse * 0.9f));
        const char* bn = bossName(boss->type);
        int nw = UiFont::measure(bn, 16);
        UiFont::draw(bn, screenWidth/2 - nw/2, by - 19, 16,
                 ColorAlpha(Color{255, 230, 230, 255}, hpPct < 0.30f ? pulse : 1.0f));
        UiFont::draw(TextFormat("%d / %d  HP  (%.1f%%)", (int)boss->health,
                 (int)boss->maxHealth, hpPct * 100.0f),
                 screenWidth/2 - bw/2 + 4, by + bh + 4, 12, ColorAlpha(WHITE, 0.75f));
    }

    // ── Indicador direcional de DANO (aponta para quem feriu o jogador) ───────
    if (hurtDirTimer > 0.0f) {
        float t = std::min(1.0f, hurtDirTimer / 1.15f);
        float a = 0.15f + 0.85f * t;
        Vector2 v = Vector2Normalize(hurtDir);
        float ang = ::atan2f(v.y, v.x);
        float radx = (sw * 0.5f) / std::max(0.01f, std::fabs(std::cos(ang)));
        float rady = (sh * 0.5f) / std::max(0.01f, std::fabs(std::sin(ang)));
        float radius = std::min(radx, rady);
        float px = sw * 0.5f + std::cos(ang) * (radius - 30.0f);
        float py = sh * 0.5f + std::sin(ang) * (radius - 30.0f);

        // trail de chevrons acelerando em direcao à fonte do dano
        for (int i = 3; i >= 0; --i) {
            float back = (float)(i + 1) * 20.0f * t;
            float bx = px - std::cos(ang) * back;
            float by = py - std::sin(ang) * back;
            float bs = 4.0f + (float)i * 1.6f;
            float ba = a * (0.20f + 0.14f * (float)(3 - i));
            float perpx = -std::sin(ang), perpy = std::cos(ang);
            Vector2 tip = {bx + std::cos(ang) * bs * 2.0f, by + std::sin(ang) * bs * 2.0f};
            Vector2 mid = {bx + std::cos(ang) * bs,       by + std::sin(ang) * bs};
            Vector2 c1  = {bx + perpx * bs,               by + perpy * bs};
            Vector2 c2  = {bx - perpx * bs,               by - perpy * bs};
            DrawTriangle(tip, mid, c1, ColorAlpha(Color{255, 60, 40, 255}, ba));
            DrawTriangle(tip, mid, c2, ColorAlpha(Color{255, 60, 40, 255}, ba));
        }
        float pulse = 0.7f + 0.3f * std::sin((float)GetTime() * 12.0f);
        float size = 14.0f;
        float perpx = -std::sin(ang), perpy = std::cos(ang);
        Vector2 tip = {px + std::cos(ang) * size, py + std::sin(ang) * size};
        Vector2 w1  = {px + perpx * size * 0.7f,  py + perpy * size * 0.7f};
        Vector2 w2  = {px - perpx * size * 0.7f,  py - perpy * size * 0.7f};
        DrawTriangle(tip, w1, w2, ColorAlpha(Color{255, 90, 60, 255}, a * pulse));
        DrawTriangleLines(tip, w1, w2, ColorAlpha(WHITE, a * 0.6f));
    }

    // ── Vinheta de HP BAIXO do player (visao vermelha nas bordas) ────────────
    if (player.health > 0.0f && player.health < player.maxHealth * 0.30f) {
        float a = (player.maxHealth * 0.30f - player.health) / (player.maxHealth * 0.30f);
        float pulse = 0.7f + 0.3f * std::sin((float)GetTime() * 5.0f);
        float edgeA = std::min(0.36f, 0.08f + a * 0.34f * pulse);
        int bandV = (int)(screenHeight * 0.11f * (0.35f + a));
        int bandH = (int)(screenWidth  * 0.11f * (0.35f + a));
        Color r0 = ColorAlpha(Color{210, 8, 18, 255}, edgeA * 0.45f);
        Color r1 = ColorAlpha(Color{210, 8, 18, 255}, edgeA);
        DrawRectangleGradientV(0, 0, screenWidth, bandV, r1, r0);
        DrawRectangleGradientV(0, screenHeight - bandV, screenWidth, bandV, r0, r1);
        DrawRectangleGradientH(0, 0, bandH, screenHeight, r1, r0);
        DrawRectangleGradientH(screenWidth - bandH, 0, bandH, screenHeight, r0, r1);
    }

    // ── Flash vermelho de dano (tela toda) — era setado mas NUNCA desenhado ───
    if (hitFlashTimer > 0.0f) {
        float alpha = std::min(0.45f, hitFlashTimer * 1.5f);
        DrawRectangle(0, 0, screenWidth, screenHeight,
                      ColorAlpha(Color{255, 20, 20, 255}, alpha));
    }
    // ── Flash BRANCO de dano pesado (elite/boss): cegante curto, por cima ────
    if (eliteFlashTimer > 0.0f) {
        float alpha = std::min(0.55f, eliteFlashTimer * 2.2f);
        DrawRectangle(0, 0, screenWidth, screenHeight, ColorAlpha(WHITE, alpha));
    }

    // Tutorial and achievement overlays
    tutorial.render(screenWidth, screenHeight);
    achievements.renderPopup(screenWidth, screenHeight);
}
