#pragma once
#include <raylib.h>

class Projectile {
public:
    Vector2 position = {0.0f, 0.0f};
    Vector2 velocity = {0.0f, 0.0f};
    float   radius           = 6.0f;
    float   speed            = 600.0f;
    float   damage           = 40.0f;
    float   maxRange         = 500.0f;
    float   distanceTraveled = 0.0f;
    bool    active           = true;
    Color   color            = YELLOW;

    bool    isGrenade        = false;
    float   explodeRadius    = 160.0f;
    bool    exploded         = false;

    int     socketMod        = 0; // 0=None 1=Piercing 2=Ricochet 3=Cryo 4=Incendiary
    int     pierceLeft       = 0;
    int     ricochetLeft     = 0;

    Projectile(Vector2 start, Vector2 direction, float dmg = 40.0f, float rng = 500.0f,
               float spd = 600.0f, Color col = YELLOW, bool grenade = false);

    void applySocket(int mod);
    void update(float dt);
    void render() const;
    bool isOutOfRange() const;
};
