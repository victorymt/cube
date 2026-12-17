#include "gameplay/ship_exhaust.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

static void TestDriveProfiles(void)
{
    ShipExhaustProfile idle = ShipExhaustProfileFor(
        SHIP_DRIVE_MANEUVER, 0.0f, 0.0f);
    assert(idle.intensity == 0.0f);
    assert(idle.flameLength <= 0.75f);

    ShipExhaustProfile maneuver = ShipExhaustProfileFor(
        SHIP_DRIVE_MANEUVER, 0.65f, 0.0f);
    ShipExhaustProfile cruise = ShipExhaustProfileFor(
        SHIP_DRIVE_MANUAL_CRUISE, 0.8f, 0.0f);
    ShipExhaustProfile supercruise = ShipExhaustProfileFor(
        SHIP_DRIVE_SUPERCRUISE, 1.0f, 0.0f);
    ShipExhaustProfile warp = ShipExhaustProfileFor(
        SHIP_DRIVE_INTERSTELLAR_WARP, 1.0f, 0.0f);
    assert(maneuver.intensity == 0.65f);
    assert(maneuver.flameLength < cruise.flameLength);
    assert(cruise.flameLength < supercruise.flameLength);
    assert(supercruise.flameLength < warp.flameLength);
    assert(warp.flameLength <= 1.35f);
    assert(warp.particleRate > cruise.particleRate);

    ShipExhaustProfile orbit = ShipExhaustProfileFor(
        SHIP_DRIVE_ORBIT, 1.0f, 0.0f);
    assert(orbit.intensity == 0.0f);
    ShipExhaustProfile atmosphere = ShipExhaustProfileFor(
        SHIP_DRIVE_MANEUVER, 1.0f, 1.0f);
    assert(atmosphere.outerColor.r > maneuver.outerColor.r);
    assert(atmosphere.outerColor.b < maneuver.outerColor.b);
}

static int EmitForDuration(float rate, float dt, int frames)
{
    float carry = 0.0f;
    int total = 0;
    for (int frame = 0; frame < frames; frame++) {
        total += ShipExhaustEmissionCount(rate, dt, &carry, 8);
    }
    return total;
}

static void TestFrameRateIndependentEmission(void)
{
    int at30 = EmitForDuration(18.0f, 1.0f / 30.0f, 120);
    int at60 = EmitForDuration(18.0f, 1.0f / 60.0f, 240);
    int at144 = EmitForDuration(18.0f, 1.0f / 144.0f, 576);
    assert(at30 == 72);
    assert(at60 == at30);
    assert(at144 == at30);

    float carry = 0.0f;
    assert(ShipExhaustEmissionCount(1000.0f, 1.0f, &carry, 8) == 8);
    assert(carry == 0.0f);
    assert(ShipExhaustEmissionCount(NAN, 1.0f, &carry, 8) == 0);
}

static void TestLocalPlume(void)
{
    ShipExhaustProfile engine = ShipExhaustProfileFor(SHIP_DRIVE_MANEUVER, 1, 0);
    ShipExhaustTrail trail = {0};
    ShipExhaustAdvance(&trail, 0.1f, &engine, 1);
    assert(trail.count == 1);
    ShipExhaustSpark left = trail.sparks[0];
    assert(left.age == 0 && left.position.x < -0.55f);
    assert(left.position.z < -1.73f && left.position.z > -1.82f);
    assert(left.velocity.z < -5 && left.velocity.x < 0);
    ShipExhaustAdvance(&trail, 0.1f, &engine, 1);
    assert(trail.count == 2 && trail.sparks[1].age == 0);
    assert(trail.sparks[1].position.x > 0.55f && trail.sparks[1].velocity.x > 0);
    assert(fabsf(trail.sparks[0].position.z - left.position.z - 0.1f*left.velocity.z) < 1e-5f);
    // Cutting the engine leaves a short afterglow. Expiration compacts
    // the trail without skipping the next spark, even during long frames.
    ShipExhaustAdvance(&trail, 0.01f, &engine, 0);
    assert(trail.count == 2 && trail.sparks[1].age > 0);
    ShipExhaustAdvance(&trail, 0.27f, &engine, 0);
    assert(trail.count == 0);
    ShipExhaustAdvance(&trail, 0.2f, &engine, 0.5f);
    assert(trail.count == 1 && trail.sparks[0].age == 0);
    assert(trail.sparks[0].color.a < left.color.a);
    assert(trail.sparks[0].velocity.z > left.velocity.z);

    ShipExhaustProfile warp = ShipExhaustProfileFor(SHIP_DRIVE_INTERSTELLAR_WARP, 1, 0);
    for (int frame = 0; frame < 600; ++frame) {
        ShipExhaustAdvance(&trail, frame % 47 ? 1.0f/60 : 0.23f, &warp, 1);
        assert(trail.count < SHIP_EXHAUST_CAPACITY);
        for (int j = 0; j < trail.count; ++j) {
            ShipExhaustSpark spark = trail.sparks[j];
            assert(spark.age < spark.lifetime && spark.position.z < -1.73f);
            assert(spark.position.z > -3.4f);
        }
    }
}

static void TestDustDistance(void)
{
    assert(ShipDustIntensity(0.5f, true) == 1.0f);
    assert(ShipDustIntensity(6.0f, true) == 0.0f);
    assert(ShipDustIntensity(2.0f, false) == 0.0f);
    float near = ShipDustIntensity(2.0f, true);
    float far = ShipDustIntensity(5.0f, true);
    assert(near > far && far > 0.0f);
    assert(ShipDustIntensity(NAN, true) == 0.0f);
}

int main(void)
{
    TestDriveProfiles();
    TestFrameRateIndependentEmission();
    TestLocalPlume();
    TestDustDistance();
    puts("ship exhaust tests passed");
    return 0;
}
