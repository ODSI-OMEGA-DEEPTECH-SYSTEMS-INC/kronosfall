#include "DestructibleProp.h"
#include <cmath>

namespace {

constexpr float kTwoPi = 6.28318530717958647692f;
constexpr int kZonePropCount = 26;

float nextUnitFloat(uint32_t& state) {
    if (state == 0) state = 0x9e3779b9u;
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return static_cast<float>(state & 0x00FFFFFFu) / 16777216.0f;
}

} // namespace

void DestructibleManager::clear() {
    props.clear();
}

void DestructibleManager::spawnForZone(Vector2 center, float safeR, float phaseR, uint32_t seed) {
    clear();

    const float minR = safeR + 120.0f;
    const float maxR = phaseR - 180.0f;
    if (maxR <= minR) return;

    uint32_t rng = (seed == 0) ? 0x9e3779b9u : seed;
    props.reserve(kZonePropCount);

    const float sectorStep = kTwoPi / static_cast<float>(kZonePropCount);
    for (int i = 0; i < kZonePropCount; ++i) {
        const float angle = static_cast<float>(i) * sectorStep + (nextUnitFloat(rng) - 0.5f) * sectorStep * 0.7f;
        const float t = 0.05f + 0.90f * nextUnitFloat(rng);
        const float dist = minR + (maxR - minR) * t;

        DestructibleProp prop;
        prop.position = {
            center.x + std::cos(angle) * dist,
            center.y + std::sin(angle) * dist
        };

        const int roll = static_cast<int>(nextUnitFloat(rng) * 3.0f);
        if (roll == 0) {
            prop.kind = PropKind::ExplosiveBarrel;
            prop.hp = prop.maxHp = 35.0f;
            prop.radius = 16.0f;
        } else if (roll == 1) {
            prop.kind = PropKind::SupplyCrate;
            prop.hp = prop.maxHp = 40.0f;
            prop.radius = 18.0f;
        } else {
            prop.kind = PropKind::Barricade;
            prop.hp = prop.maxHp = 90.0f;
            prop.radius = 24.0f;
        }

        props.push_back(prop);
    }
}

bool DestructibleManager::damageAt(Vector2 pos, float hitR, float dmg,
                                   std::vector<Vector2>& outBarrelBlasts,
                                   std::vector<Vector2>& outCrateDrops) {
    bool hitAny = false;
    for (DestructibleProp& p : props) {
        if (p.destroyed) continue;

        const float dx = p.position.x - pos.x;
        const float dy = p.position.y - pos.y;
        const float reach = hitR + p.radius;
        if (dx * dx + dy * dy > reach * reach) continue;

        hitAny = true;
        p.hp -= dmg;
        p.hitFlash = 0.15f;

        if (p.hp <= 0.0f) {
            p.hp = 0.0f;
            p.destroyed = true;
            if (p.kind == PropKind::ExplosiveBarrel) {
                outBarrelBlasts.push_back(p.position);
            } else if (p.kind == PropKind::SupplyCrate) {
                outCrateDrops.push_back(p.position);
            }
        }
    }
    return hitAny;
}

void DestructibleManager::update(float dt) {
    if (dt <= 0.0f) return;
    for (DestructibleProp& p : props) {
        if (p.hitFlash > 0.0f) {
            p.hitFlash -= dt;
            if (p.hitFlash < 0.0f) p.hitFlash = 0.0f;
        }
    }
}
