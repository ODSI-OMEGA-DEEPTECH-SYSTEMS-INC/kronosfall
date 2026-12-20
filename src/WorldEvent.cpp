#include "WorldEvent.h"
#include "UiFont.h"
#include <algorithm>
#include <cmath>

static constexpr float kWorldEventPi = 3.14159265f;

static const char* eventFallbackTitle(WorldEventType type) {
    switch (type) {
        case WorldEventType::HackTerminal: return "HACKEAR TERMINAL";
        case WorldEventType::KronosConvoy: return "COMBOIO KRONOS";
        case WorldEventType::EliteBounty:  return "ALVO DE ELITE";
        default:                           return "EVENTO";
    }
}

static const char* eventFallbackObjective(WorldEventType type) {
    switch (type) {
        case WorldEventType::HackTerminal: return "Fique na area para hackear";
        case WorldEventType::KronosConvoy: return "Destrua o comboio alvo";
        case WorldEventType::EliteBounty:  return "Elimine o campeao de elite";
        default:                           return "";
    }
}

static Color eventAccentColor(WorldEventType type) {
    switch (type) {
        case WorldEventType::HackTerminal: return Color{0, 225, 255, 255};
        case WorldEventType::KronosConvoy: return Color{255, 165, 30, 255};
        case WorldEventType::EliteBounty:  return Color{255, 215, 0, 255};
        default:                           return WHITE;
    }
}

void WorldEventManager::reset() {
    current = WorldEvent{};
    spawnCooldown = 25.0f;
    eventsCompleted = 0;
    pendingReward_ = false;
    pendingCredits_ = 0;
    pendingXP_ = 0;
    pendingDropPos_ = {0.0f, 0.0f};
    maxTimer_ = 90.0f;
}

void WorldEventManager::spawnEvent(WorldEventType type, Vector2 pos, int phase) {
    pendingReward_ = false;
    pendingCredits_ = 0;
    pendingXP_ = 0;
    pendingDropPos_ = {0.0f, 0.0f};

    if (type == WorldEventType::None) {
        current = WorldEvent{};
        return;
    }

    int p = std::max(1, phase);
    WorldEvent ev;
    ev.type = type;
    ev.active = true;
    ev.completed = false;
    ev.failed = false;
    ev.position = pos;
    ev.destination = pos;
    ev.progress = 0.0f;
    ev.targetSpawned = false;
    ev.waveTriggered = false;

    switch (type) {
        case WorldEventType::HackTerminal:
            ev.radius = 140.0f;
            ev.duration = 20.0f;
            ev.timer = 90.0f;
            ev.rewardCredits = 250 + (p - 1) * 75;
            ev.rewardXP = 300 + (p - 1) * 100;
            ev.titleKey = "event.hack.title";
            ev.descKey = "event.hack.desc";
            break;
        case WorldEventType::KronosConvoy:
            ev.radius = 180.0f;
            ev.duration = 1.0f;
            ev.timer = 110.0f;
            ev.rewardCredits = 350 + (p - 1) * 100;
            ev.rewardXP = 420 + (p - 1) * 120;
            ev.titleKey = "event.convoy.title";
            ev.descKey = "event.convoy.desc";
            break;
        case WorldEventType::EliteBounty:
            ev.radius = 160.0f;
            ev.duration = 1.0f;
            ev.timer = 100.0f;
            ev.rewardCredits = 320 + (p - 1) * 90;
            ev.rewardXP = 400 + (p - 1) * 120;
            ev.titleKey = "event.bounty.title";
            ev.descKey = "event.bounty.desc";
            break;
        default:
            break;
    }

    maxTimer_ = std::max(1.0f, ev.timer);
    current = ev;
}

void WorldEventManager::spawnRandomEvent(Vector2 center, float safeRadius, float phaseRadius, int phase) {
    if (current.active) return;

    float minR = std::max(0.0f, safeRadius + 160.0f);
    float maxR = std::max(minR + 80.0f, phaseRadius * 0.78f);
    int iMin = (int)std::round(minR);
    int iMax = (int)std::round(maxR);
    float dist = (float)GetRandomValue(iMin, std::max(iMin, iMax));
    float angle = (float)GetRandomValue(0, 359) * (kWorldEventPi / 180.0f);

    Vector2 pos = {
        center.x + std::cos(angle) * dist,
        center.y + std::sin(angle) * dist
    };

    int roll = GetRandomValue(1, 3);
    WorldEventType type = static_cast<WorldEventType>(roll);
    spawnEvent(type, pos, phase);
}

void WorldEventManager::update(float dt, Vector2 playerPos, bool inSafeZone,
                               int& outRewardCredits, int& outRewardXP,
                               bool& outSpawnRareDrop, Vector2& outDropPos,
                               bool& outNeedWave, Vector2& outWavePos) {
    outRewardCredits = 0;
    outRewardXP = 0;
    outSpawnRareDrop = false;
    outDropPos = {0.0f, 0.0f};
    outNeedWave = false;
    outWavePos = {0.0f, 0.0f};

    if (pendingReward_) {
        outRewardCredits = pendingCredits_;
        outRewardXP = pendingXP_;
        outSpawnRareDrop = true;
        outDropPos = pendingDropPos_;
        pendingReward_ = false;
    }

    if (dt <= 0.0f) return;

    if (!current.active) {
        if (!inSafeZone && spawnCooldown > 0.0f) {
            spawnCooldown = std::max(0.0f, spawnCooldown - dt);
        }
        return;
    }

    if (current.type == WorldEventType::HackTerminal) {
        float dx = playerPos.x - current.position.x;
        float dy = playerPos.y - current.position.y;
        float distSq = dx * dx + dy * dy;
        if (distSq <= current.radius * current.radius) {
            if (current.progress >= 0.0f && !current.waveTriggered) {
                current.waveTriggered = true;
                outNeedWave = true;
                outWavePos = current.position;
            }
            current.progress += dt;
            if (current.progress >= current.duration) {
                current.progress = current.duration;
                current.active = false;
                current.completed = true;
                current.failed = false;
                ++eventsCompleted;
                spawnCooldown = 45.0f;
                outRewardCredits = current.rewardCredits;
                outRewardXP = current.rewardXP;
                outSpawnRareDrop = true;
                outDropPos = current.position;
                return;
            }
        }
    } else if (current.type == WorldEventType::KronosConvoy ||
               current.type == WorldEventType::EliteBounty) {
        if (!current.targetSpawned) {
            current.targetSpawned = true;
            current.waveTriggered = true;
            outNeedWave = true;
            outWavePos = current.position;
        }
    }

    current.timer -= dt;
    if (current.timer <= 0.0f) {
        current.timer = 0.0f;
        current.active = false;
        current.failed = true;
        spawnCooldown = 35.0f;
    }
}

bool WorldEventManager::notifyTargetEnemyKilled(Vector2 pos) {
    if (!current.active) return false;
    if (current.type != WorldEventType::KronosConvoy &&
        current.type != WorldEventType::EliteBounty) {
        return false;
    }

    current.active = false;
    current.completed = true;
    current.failed = false;
    current.progress = current.duration;
    ++eventsCompleted;
    spawnCooldown = 45.0f;

    pendingReward_ = true;
    pendingCredits_ = current.rewardCredits;
    pendingXP_ = current.rewardXP;
    pendingDropPos_ = pos;
    return true;
}

static void drawGroundRing(float x, float z, float radius, float y, int segments,
                           float fillFrac, Color col) {
    int fullSegs = std::max(1, (int)std::round(segments * std::max(0.0f, std::min(1.0f, fillFrac))));
    for (int i = 0; i < fullSegs; ++i) {
        float a0 = (2.0f * kWorldEventPi * i) / (float)segments;
        float a1 = (2.0f * kWorldEventPi * (i + 1)) / (float)segments;
        Vector3 p0 = { x + std::cos(a0) * radius, y, z + std::sin(a0) * radius };
        Vector3 p1 = { x + std::cos(a1) * radius, y, z + std::sin(a1) * radius };
        DrawLine3D(p0, p1, col);
    }
}

void WorldEventManager::render3D() const {
    if (!current.active || current.type == WorldEventType::None) return;

    float x = current.position.x;
    float z = current.position.y;
    float t = (float)GetTime();
    float pulse = 0.5f + 0.5f * std::sin(t * 4.5f);
    Color col = eventAccentColor(current.type);

    // Outer event radius ring
    drawGroundRing(x, z, current.radius, 0.30f, 36, 1.0f, ColorAlpha(col, 0.35f + 0.25f * pulse));

    // Vertical beacon column
    DrawCylinderEx({ x, 0.2f, z }, { x, 190.0f, z },
                   4.5f + pulse * 2.0f, 1.2f, 10, ColorAlpha(col, 0.14f + 0.08f * pulse));

    if (current.type == WorldEventType::HackTerminal) {
        // Base pad + terminal pylon + pulsing data orb
        DrawCylinderEx({ x, 0.0f, z }, { x, 4.0f, z }, 20.0f, 16.0f, 12, Color{24, 34, 48, 255});
        DrawCylinderEx({ x, 4.0f, z }, { x, 42.0f, z }, 8.5f, 6.0f, 8, Color{36, 52, 72, 255});
        DrawCube({ x, 30.0f, z }, 14.0f, 10.0f, 14.0f, ColorAlpha(col, 0.70f + 0.25f * pulse));
        DrawSphereEx({ x, 56.0f + std::sin(t * 3.0f) * 3.5f, z }, 7.0f, 8, 8,
                     ColorAlpha(col, 0.80f + 0.20f * pulse));

        // Circular progress ring on ground
        float frac = (current.duration > 0.0f) ? (current.progress / current.duration) : 0.0f;
        drawGroundRing(x, z, 36.0f, 0.55f, 32, 1.0f, ColorAlpha(Color{20, 40, 60, 255}, 0.55f));
        if (frac > 0.0f) {
            drawGroundRing(x, z, 36.0f, 0.85f, 32, frac, ColorAlpha(col, 0.95f));
            drawGroundRing(x, z, 38.0f, 0.85f, 32, frac, ColorAlpha(col, 0.75f));
        }
    } else if (current.type == WorldEventType::KronosConvoy) {
        // Amber convoy beacon
        DrawCylinderEx({ x, 0.0f, z }, { x, 6.0f, z }, 18.0f, 12.0f, 10, Color{58, 36, 16, 255});
        DrawCylinderEx({ x, 6.0f, z }, { x, 34.0f, z }, 6.0f, 4.0f, 8, ColorAlpha(col, 0.65f + 0.25f * pulse));
        DrawSphereEx({ x, 46.0f + std::sin(t * 4.0f) * 3.0f, z }, 8.5f, 8, 8,
                     ColorAlpha(col, 0.85f + 0.15f * pulse));
        drawGroundRing(x, z, 30.0f + pulse * 10.0f, 0.60f, 24, 1.0f, ColorAlpha(col, 0.75f));
    } else if (current.type == WorldEventType::EliteBounty) {
        // Gold bounty beacon
        DrawCylinderEx({ x, 0.0f, z }, { x, 5.0f, z }, 16.0f, 12.0f, 8, Color{55, 45, 14, 255});
        DrawCylinderEx({ x, 5.0f, z }, { x, 40.0f, z }, 5.0f, 2.5f, 6, ColorAlpha(col, 0.70f + 0.25f * pulse));
        DrawCube({ x, 52.0f + std::sin(t * 3.5f) * 4.0f, z }, 12.0f, 12.0f, 12.0f,
                 ColorAlpha(col, 0.85f + 0.15f * pulse));
        drawGroundRing(x, z, 28.0f + pulse * 12.0f, 0.60f, 24, 1.0f, ColorAlpha(col, 0.80f));
    }
}

void WorldEventManager::renderHUD(int screenW, int screenH) const {
    (void)screenW;
    (void)screenH;
    if (!current.active || current.type == WorldEventType::None) return;

    const int x = 10;
    const int y = 126;
    const int w = 276;
    const int h = 58;

    Color accent = eventAccentColor(current.type);
    float t = (float)GetTime();
    float pulse = 0.65f + 0.35f * std::sin(t * 4.0f);

    DrawRectangle(x, y, w, h, ColorAlpha(Color{6, 10, 20, 255}, 0.86f));
    DrawRectangleLinesEx({ (float)x, (float)y, (float)w, (float)h }, 1.5f, ColorAlpha(accent, 0.85f * pulse));

    const char* title = eventFallbackTitle(current.type);
    UiFont::draw(title, x + 8, y + 6, 12, accent);

    const char* timeStr = TextFormat("%.0fs", std::max(0.0f, current.timer));
    int tw = UiFont::measure(timeStr, 12);
    Color timeCol = current.timer < 15.0f ? Color{255, 80, 80, 255} : Color{220, 230, 240, 255};
    UiFont::draw(timeStr, x + w - tw - 8, y + 6, 12, timeCol);

    UiFont::draw(eventFallbackObjective(current.type), x + 8, y + 23, 10, ColorAlpha(WHITE, 0.80f));

    // Progress / timer bar
    int barX = x + 8;
    int barY = y + 40;
    int barW = w - 16;
    int barH = 10;
    DrawRectangle(barX, barY, barW, barH, ColorAlpha(Color{20, 26, 40, 255}, 0.90f));

    float frac = 0.0f;
    if (current.type == WorldEventType::HackTerminal) {
        frac = (current.duration > 0.0f) ? (current.progress / current.duration) : 0.0f;
    } else {
        frac = (maxTimer_ > 0.0f) ? (current.timer / maxTimer_) : 0.0f;
    }
    frac = std::max(0.0f, std::min(1.0f, frac));
    DrawRectangle(barX, barY, (int)(barW * frac), barH, ColorAlpha(accent, 0.90f));

    if (current.type == WorldEventType::HackTerminal) {
        const char* pctStr = TextFormat("%d%%", (int)std::round(frac * 100.0f));
        int pw = UiFont::measure(pctStr, 9);
        UiFont::draw(pctStr, barX + barW / 2 - pw / 2, barY + 1, 9, Color{6, 10, 20, 255});
    }
}
