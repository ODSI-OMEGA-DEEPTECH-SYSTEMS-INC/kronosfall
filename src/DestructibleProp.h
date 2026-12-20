#pragma once
#include <raylib.h>
#include <cstdint>
#include <vector>

enum class PropKind {
    ExplosiveBarrel = 0,
    SupplyCrate,
    Barricade
};

struct DestructibleProp {
    Vector2  position  = {0.0f, 0.0f};
    PropKind kind      = PropKind::SupplyCrate;
    float    hp        = 40.0f;
    float    maxHp     = 40.0f;
    float    radius    = 18.0f;
    bool     destroyed = false;
    float    hitFlash  = 0.0f;
};

class DestructibleManager {
public:
    std::vector<DestructibleProp> props;

    void clear();
    void spawnForZone(Vector2 center, float safeR, float phaseR, uint32_t seed);
    bool damageAt(Vector2 pos, float hitR, float dmg,
                  std::vector<Vector2>& outBarrelBlasts,
                  std::vector<Vector2>& outCrateDrops);
    void update(float dt);
};
