#pragma once
#include <raylib.h>

class EnemyProjectile {
public:
    Vector2 position = {0.0f, 0.0f};
    Vector2 velocity = {0.0f, 0.0f};
    float   radius           = 5.0f;
    float   speed            = 320.0f;
    float   damage           = 10.0f;
    float   maxRange         = 420.0f;
    float   distanceTraveled = 0.0f;
    bool    active           = true;
    Color   color            = {255, 100, 0, 255};

    EnemyProjectile(Vector2 start, Vector2 dir, float dmg, float spd, Color col, float maxRng = 420.0f);

    void update(float dt);
    void render() const;
    bool isOutOfRange() const;
    bool hitsPlayer(Vector2 playerPos, float playerRadius) const;
};
