#include "gameplay/ship_exhaust.h"

#include "raymath.h"

#include <math.h>

static unsigned char MixChannel(unsigned char from, unsigned char to,
                                float amount)
{
    return (unsigned char)Clamp((float)from + ((float)to - (float)from) *
                                amount, 0.0f, 255.0f);
}

static Color MixColor(Color from, Color to, float amount)
{
    amount = Clamp(amount, 0.0f, 1.0f);
    return (Color){
        MixChannel(from.r, to.r, amount),
        MixChannel(from.g, to.g, amount),
        MixChannel(from.b, to.b, amount),
        MixChannel(from.a, to.a, amount)
    };
}

ShipExhaustProfile ShipExhaustProfileFor(ShipDriveMode mode, float demand,
                                         float atmosphereDensity)
{
    ShipExhaustProfile profile = {
        .intensity = 0.0f,
        .flameLength = 0.72f,
        .outerRadius = 0.15f,
        .particleRate = 10.0f,
        .coreColor = { 226, 247, 255, 240 },
        .outerColor = { 76, 156, 255, 170 }
    };
    if (!isfinite(demand) || !isfinite(atmosphereDensity) ||
        mode < SHIP_DRIVE_MANEUVER ||
        mode > SHIP_DRIVE_INTERSTELLAR_WARP) {
        return profile;
    }
    profile.intensity = Clamp(demand, 0.0f, 1.0f);
    switch (mode) {
    case SHIP_DRIVE_ORBIT:
        profile.intensity = 0.0f;
        break;
    case SHIP_DRIVE_MANUAL_CRUISE:
        profile.flameLength = 0.90f;
        profile.outerRadius = 0.16f;
        profile.particleRate = 12.0f;
        break;
    case SHIP_DRIVE_APPROACH:
        profile.flameLength = 0.82f;
        profile.outerRadius = 0.16f;
        profile.particleRate = 12.0f;
        break;
    case SHIP_DRIVE_SUPERCRUISE:
        profile.flameLength = 1.10f;
        profile.outerRadius = 0.18f;
        profile.particleRate = 15.0f;
        break;
    case SHIP_DRIVE_INTERSTELLAR_WARP:
        profile.flameLength = 1.35f;
        profile.outerRadius = 0.19f;
        profile.particleRate = 18.0f;
        profile.coreColor = (Color){ 232, 255, 255, 245 };
        profile.outerColor = (Color){ 86, 210, 255, 180 };
        return profile;
    case SHIP_DRIVE_MANEUVER:
    default:
        break;
    }
    Color atmosphericEdge = { 255, 166, 84, 145 };
    profile.outerColor = MixColor(
        profile.outerColor, atmosphericEdge,
        Clamp(atmosphereDensity, 0.0f, 1.0f) * 0.16f);
    return profile;
}

int ShipExhaustEmissionCount(float rate, float dt, float *carry,
                             int maximumPerFrame)
{
    if (!carry || !isfinite(*carry) || *carry < 0.0f ||
        !isfinite(rate) || rate <= 0.0f || !isfinite(dt) || dt <= 0.0f ||
        maximumPerFrame <= 0) {
        if (carry && (!isfinite(*carry) || *carry < 0.0f)) *carry = 0.0f;
        return 0;
    }
    *carry += rate * dt;
    int count = (int)floorf(*carry);
    if (count <= 0) return 0;
    *carry -= (float)count;
    if (count > maximumPerFrame) {
        count = maximumPerFrame;
        *carry = 0.0f;
    }
    return count;
}

Vector3 ShipExhaustNozzle(int index)
{
    return (Vector3){ index == 0 ? -0.65f : 0.65f, -0.03f, -1.73f };
}

Vector3 ShipExhaustDirection(int index)
{
    return Vector3Normalize((Vector3){ index == 0 ? -0.30f : 0.30f, 0, -1 });
}

static float ExhaustRandom(ShipExhaustTrail *trail)
{
    uint32_t value = trail->random ? trail->random : 0x6d2b79f5u;
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    trail->random = value;
    return (float)(value >> 8) * (1.0f / 16777216.0f);
}

void ShipExhaustAdvance(ShipExhaustTrail *trail, float dt,
                        const ShipExhaustProfile *profile, float intensity)
{
    if (!trail || !isfinite(dt) || dt <= 0) return;
    // Movement for this tick has already finished. Age the old sparks
    // before spawning new ones at the current frame's nozzle positions.
    int live = 0;
    for (int i = 0; i < trail->count; ++i) {
        ShipExhaustSpark spark = trail->sparks[i];
        spark.age += dt;
        if (spark.age >= spark.lifetime) continue;
        spark.position = Vector3Add(spark.position, Vector3Scale(spark.velocity, dt));
        trail->sparks[live++] = spark;
    }
    trail->count = live;
    if (!profile || !isfinite(intensity) || intensity <= 0.01f) return;
    intensity = fminf(intensity, 1.0f);
    int born = ShipExhaustEmissionCount(profile->particleRate * intensity,
                                         dt, &trail->carry, 4);
    for (int i = 0; i < born && trail->count < SHIP_EXHAUST_CAPACITY; ++i) {
        int index = (int)(trail->nozzle++ & 1u);
        Vector3 axis = ShipExhaustDirection(index);
        float x = (ExhaustRandom(trail) - 0.5f) * 0.12f;
        float y = (ExhaustRandom(trail) - 0.5f) * 0.12f;
        Vector3 jitter = { x, y, 0 };
        ShipExhaustSpark *spark = &trail->sparks[trail->count++];
        *spark = (ShipExhaustSpark){
            .position = Vector3Add(ShipExhaustNozzle(index),
                                   Vector3Add(Vector3Scale(axis, 0.08f), jitter)),
            .velocity = Vector3Add(Vector3Scale(axis, 2.4f + intensity * 3.2f),
                                   Vector3Scale(jitter, 1.8f)),
            .color = profile->outerColor
        };
        spark->color.a = (unsigned char)(90.0f + intensity * 70.0f);
        spark->size = 0.035f + ExhaustRandom(trail) * 0.025f;
        spark->lifetime = 0.16f + ExhaustRandom(trail) * 0.10f;
    }
}

float ShipDustIntensity(float groundDistance, bool haveGround)
{
    if (!haveGround || !isfinite(groundDistance) ||
        groundDistance >= 6.0f) {
        return 0.0f;
    }
    if (groundDistance <= 1.25f) return 1.0f;
    float amount = Clamp((6.0f - groundDistance) / 4.75f, 0.0f, 1.0f);
    return amount * amount * (3.0f - 2.0f * amount);
}
