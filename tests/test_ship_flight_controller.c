#include "gameplay/ship_flight_controller.h"

#include "raymath.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

static bool Near(float a, float b, float tolerance)
{
    return fabsf(a - b) <= tolerance;
}

static void TestRelativeSpeedClamp(void)
{
    Vector3 clamped = ShipFlightClampRelativeVelocity(
        (Vector3){ 13.0f, 4.0f, 0.0f },
        (Vector3){ 3.0f, 4.0f, 0.0f }, 8.0f);
    assert(Near(clamped.x, 11.0f, 0.0001f));
    assert(Near(clamped.y, 4.0f, 0.0001f));
}

static void TestApproachIsFrameRateIndependent(void)
{
    Vector3 desired = { 40.0f, 0.0f, 0.0f };
    Vector3 coarse = Vector3Zero();
    Vector3 fine = Vector3Zero();
    for (int i = 0; i < 10; i++) {
        coarse = ShipFlightApproachVelocity(coarse, desired, 6.0f, 10.0f,
                                            0.1f);
    }
    for (int i = 0; i < 100; i++) {
        fine = ShipFlightApproachVelocity(fine, desired, 6.0f, 10.0f,
                                          0.01f);
    }
    assert(Near(coarse.x, 6.0f, 0.0001f));
    assert(Near(fine.x, coarse.x, 0.0001f));
}

// Drive bench only. The surface collision solver currently supports small hulls.
static const ShipSurfaceDrive carrier = {
    .massKg = 5e8f, .maneuverN = 1.5e9f, .cruiseN = 2e9f,
    .boostNPerMps = 2.5e6f, .reverseN = 3e9f, .brakeNPerMps = 2.5e7f,
    .dragNPerMps = 5e6f, .vectoring = .35f
};

static double BrakeRun(const ShipSurfaceDrive *d, float speed, float dt)
{
    ShipSurfaceInput flight = {.mode = SHIP_SURFACE_BRAKE, .velocity = {0,0,speed},
        .speedLimit = 3200, .dt = dt};
    ShipBrakeCarry carry = {0};
    ShipBrakeCarry *state = d == &ShipExplorerDrive ? NULL : &carry;
    double distance = 0;
    for (int i = 0; i < 70000 && flight.velocity.z > 0; ++i) {
        float v = flight.velocity.z;
        assert(ShipFlightSurfaceStep(d, &flight, state, &flight.velocity));
        assert(flight.velocity.z >= 0 && flight.velocity.z < v);
        distance += flight.velocity.z * dt;
    }
    assert(Vector3LengthSqr(flight.velocity) == 0 && carry.remainderMps == 0);
    return distance;
}

static void TestSurfaceBraking(void)
{
    ShipSurfaceDrive fixed = carrier;
    fixed.brakeNPerMps = 0;
    assert(ShipFlightStopDistance(&fixed, 150) == 1875);
    assert(ShipFlightStopDistance(&carrier, 150) == 1800);
    assert(ShipFlightStopDistance(&ShipExplorerDrive, 150) == 234);
    assert(ShipFlightStopDistance(&ShipLadenDrive, 150) == 936);
    const ShipSurfaceDrive *drives[] = {&ShipExplorerDrive, &ShipLadenDrive, &carrier, &fixed};
    const float speeds[] = {30, 120, 144, 150, 280, 3200};
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 6; ++j) {
            float speed = speeds[j];
            double estimate = ShipFlightStopDistance(drives[i], speed);
            double coarse = BrakeRun(drives[i], speed, 1.f/60);
            double fine = BrakeRun(drives[i], speed, 1.f/120);
            // Travel uses the velocity at the end of each fixed step.
            assert(coarse <= fine && fine < estimate);
            assert(estimate - coarse <= speed / 60 + .01);
            assert(estimate - fine <= speed / 120 + .01);
        }
    }
}

static void TestSurfaceHandling(void)
{
    const ShipSurfaceDrive *drives[] = {&ShipExplorerDrive, &carrier};
    float launch[2], cruise[2], drift[2];
    for (int i = 0; i < 2; ++i) {
        ShipSurfaceInput f = {.mode = SHIP_SURFACE_MANEUVER, .command = {0,0,1},
            .speedLimit = 280, .dt = 1.f/60};
        for (int t = 0; t < 60; ++t)
            assert(ShipFlightSurfaceStep(drives[i], &f, NULL, &f.velocity));
        launch[i] = f.velocity.z;
        f.mode = SHIP_SURFACE_CRUISE;
        f.velocity = Vector3Zero();
        f.command = (Vector3){0,0,150};
        for (int t = 0; t < 120; ++t)
            assert(ShipFlightSurfaceStep(drives[i], &f, NULL, &f.velocity));
        cruise[i] = f.velocity.z;
        // At equal airspeed rotate the requested track 90 degrees. Measure
        // displacement along the old course until the ship faces halfway.
        f.velocity = (Vector3){0,0,150};
        f.command = (Vector3){150,0,0};
        drift[i] = 0;
        for (int t = 0; t < 6000 && f.velocity.x < f.velocity.z; ++t) {
            assert(ShipFlightSurfaceStep(drives[i], &f, NULL, &f.velocity));
            drift[i] += f.velocity.z * f.dt;
        }
        assert(f.velocity.x >= f.velocity.z && f.velocity.z > 0);
        printf("drive %.0f kg, launch (1s) %.2f m/s, cruise (2s) %.2f m/s, "
               "drift to 45 degrees %.1f m, stop from 150 m/s %.1f m\n",
               drives[i]->massKg, launch[i], cruise[i], drift[i],
               BrakeRun(drives[i], 150, f.dt));
    }
    assert(Near(launch[0], 30, .001f) && Near(launch[1], 3, .001f));
    assert(cruise[0] > 90 && cruise[1] < 12);
    assert(drift[0] > 200 && drift[0] < 300 && drift[1] > 10 * drift[0]);

    // Change payload alone, then lateral thruster authority alone.
    ShipSurfaceDrive loaded = ShipExplorerDrive;
    loaded.massKg *= 2;
    ShipSurfaceInput f = {.mode = SHIP_SURFACE_MANEUVER, .command = {1,0,0},
        .velocity = {0,0,30}, .speedLimit = 280, .dt = .1f};
    Vector3 next;
    assert(ShipFlightSurfaceStep(&loaded, &f, NULL, &next));
    assert(Near(next.x, 1.5f, .001f) && next.z == 30);
    assert(ShipFlightStopDistance(&loaded, 150) == 468);
    loaded.vectoring = .25f;
    assert(ShipFlightSurfaceStep(&loaded, &f, NULL, &next));
    assert(Near(next.x, .375f, .001f) && next.z == 30);
    loaded.massKg = 0;
    assert(!ShipFlightSurfaceStep(&loaded, &f, NULL, &next));
    assert(Near(next.x, .375f, .001f) && next.z == 30);
    f.dt = NAN;
    assert(!ShipFlightSurfaceStep(&carrier, &f, NULL, &next));
    assert(ShipFlightStopDistance(&carrier, INFINITY) == 0);
}

static void TestSurfaceMomentumAndDrag(void)
{
    ShipSurfaceInput f = {.mode = SHIP_SURFACE_MANEUVER, .velocity = {0,0,150},
        .speedLimit = 280, .dt = .1f};
    Vector3 next;
    assert(ShipFlightSurfaceStep(&ShipExplorerDrive, &f, NULL, &next));
    assert(Near(next.z, 145, .001f));
    assert(ShipFlightSurfaceStep(&carrier, &f, NULL, &next));
    assert(Near(next.z, 149.25f, .001f));
    f.velocity.z = 30;
    f.density = 1;
    assert(ShipFlightSurfaceStep(&ShipExplorerDrive, &f, NULL, &next));
    assert(next.z > 29 && next.z < 30);
    f.density = 0;
    assert(ShipFlightSurfaceStep(&ShipExplorerDrive, &f, NULL, &next));
    assert(next.z == 30);
    f.command = (Vector3){2,0,0};
    assert(!ShipFlightSurfaceStep(&ShipExplorerDrive, &f, NULL, &next));
    assert(next.x == 0 && next.z == 30);
    f.mode = SHIP_SURFACE_BRAKE;
    f.command.x = NAN;
    assert(ShipFlightSurfaceStep(&ShipExplorerDrive, &f, NULL, &next));
    assert(next.x == 0 && next.z < 30);
    ShipBrakeCarry carry = {.remainderMps = 1.e-6};
    f.dt = 0;
    assert(ShipFlightSurfaceStep(&carrier, &f, &carry, &next));
    assert(next.z == 30 && carry.remainderMps == 1.e-6);
    f = (ShipSurfaceInput){.mode = SHIP_SURFACE_CRUISE, .speedLimit=280, .dt=.01f};
    assert(ShipFlightSurfaceStep(&carrier, &f, &carry, &next));
    assert(carry.remainderMps == 0);
}

static void TestMovingTargetGuidanceAndBraking(void)
{
    ShipFlightGuidance guidance;
    ShipFlightGuidanceInput input = {
        .position = { 0.0f, 0.0f, 0.0f },
        .velocity = { 0.0f, 0.0f, 0.0f },
        .targetPosition = { 1000.0f, 0.0f, 0.0f },
        .targetVelocity = { 0.0f, 0.0f, 17.0f },
        .safeDistance = 1.0f,
        .arrivalTolerance = 0.05f,
        .maxSpeed = 40.0f,
        .acceleration = 6.0f,
        .deceleration = 10.0f,
        .dt = 1.0f
    };
    assert(ShipFlightGuideToTarget(&input, &guidance));
    assert(!guidance.arrived);
    assert(Near(guidance.velocity.z, 17.0f * 6.0f /
                                    sqrtf(40.0f * 40.0f + 17.0f * 17.0f),
                0.0001f));
    assert(guidance.desiredSpeed == 40.0f);

    input.position.x = 998.80f;
    input.velocity = (Vector3){ 5.0f, 0.0f, 17.0f };
    input.dt = 0.1f;
    assert(ShipFlightGuideToTarget(&input, &guidance));
    assert(!guidance.arrived);
    assert(guidance.desiredSpeed < 5.0f);
    assert(guidance.velocity.x < 5.0f);

    input.position.x = 998.97f;
    input.velocity = (Vector3){ 0.02f, 0.0f, 17.0f };
    assert(ShipFlightGuideToTarget(&input, &guidance));
    assert(guidance.arrived);
    assert(Near(guidance.velocity.z, 17.0f, 0.0001f));
}

static void TestInvalidInputs(void)
{
    ShipFlightGuidance guidance;
    ShipFlightGuidanceInput input = {
        .maxSpeed = 40.0f,
        .acceleration = 6.0f,
        .deceleration = 10.0f,
        .dt = 0.1f
    };
    assert(!ShipFlightGuideToTarget(NULL, &guidance));
    assert(!ShipFlightGuideToTarget(&input, NULL));
    input.dt = NAN;
    assert(!ShipFlightGuideToTarget(&input, &guidance));
}

static void TestCircularOrbitTracksMovingCenter(void)
{
    ShipCircularOrbitInput input = {
        .center = { 100.0f, 20.0f, -30.0f },
        .centerVelocity = { 4.0f, 0.0f, -2.0f },
        .position = { 108.0f, 20.0f, -30.0f },
        .normal = { 0.0f, 1.0f, 0.0f },
        .gravitationalParameter = 32.0f,
        .radius = 8.0f,
        .dt = 0.25f
    };
    ShipCircularOrbitState orbit;
    assert(ShipFlightStepCircularOrbit(&input, &orbit));
    assert(Near(Vector3Distance(orbit.position, input.center), 8.0f,
                0.0001f));
    assert(Near(orbit.speed, 2.0f, 0.0001f));
    assert(Near(Vector3Length(Vector3Subtract(orbit.velocity,
                                              input.centerVelocity)),
                2.0f, 0.0001f));
    assert(Near(Vector3DotProduct(orbit.radial, orbit.tangent), 0.0f,
                0.0001f));
}

static void TestCircularOrbitHasNoLongTermRadiusDrift(void)
{
    const float radius = 0.34f;
    const float mu = 0.88f;
    Vector3 center = { 1000.0f, 0.0f, 0.0f };
    Vector3 position = Vector3Add(center, (Vector3){ radius, 0.0f, 0.0f });
    Vector3 radial = { 1.0f, 0.0f, 0.0f };
    ShipCircularOrbitState orbit = { 0 };
    for (int frame = 0; frame < 60 * 30; frame++) {
        assert(ShipFlightStepCircularOrbit(&(ShipCircularOrbitInput){
            .center = center,
            .centerVelocity = { 0.0f, 0.0f, 17.0f },
            .position = Vector3Add(center, Vector3Scale(radial, radius)),
            .normal = { 0.0f, 1.0f, 0.0f },
            .gravitationalParameter = mu,
            .radius = radius,
            .dt = 1.0f / 60.0f
        }, &orbit));
        position = orbit.position;
        radial = orbit.radial;
    }
    assert(Near(Vector3Distance(position, center), radius, 0.0001f));
}

static void TestCircularOrbitRejectsInvalidInputs(void)
{
    ShipCircularOrbitState orbit;
    ShipCircularOrbitInput input = {
        .position = { 1.0f, 0.0f, 0.0f },
        .normal = { 0.0f, 1.0f, 0.0f },
        .gravitationalParameter = 1.0f,
        .radius = 1.0f,
        .dt = 0.1f
    };
    assert(!ShipFlightStepCircularOrbit(NULL, &orbit));
    assert(!ShipFlightStepCircularOrbit(&input, NULL));
    input.normal = input.position;
    assert(!ShipFlightStepCircularOrbit(&input, &orbit));
    input.normal = (Vector3){ 0.0f, 1.0f, 0.0f };
    input.gravitationalParameter = NAN;
    assert(!ShipFlightStepCircularOrbit(&input, &orbit));
}

static void TestTypicalInterplanetaryPacing(void)
{
    const float dt = 1.0f / 60.0f;
    ShipFlightGuidanceInput input = {
        .position = { 0.0f, 0.0f, 0.0f },
        .velocity = { 0.0f, 0.0f, 0.0f },
        .targetPosition = { 1800.0f, 0.0f, 0.0f },
        .targetVelocity = { 0.0f, 0.0f, 17.0f },
        .safeDistance = 1.0f,
        .arrivalTolerance = 0.05f,
        .maxSpeed = 40.0f,
        .acceleration = 6.0f,
        .deceleration = 10.0f,
        .dt = dt
    };
    ShipFlightGuidance guidance = { 0 };
    float elapsed = 0.0f;
    for (int frame = 0; frame < 60 * 90; frame++) {
        assert(ShipFlightGuideToTarget(&input, &guidance));
        if (guidance.arrived) break;
        input.velocity = guidance.velocity;
        input.position = Vector3Add(input.position,
                                    Vector3Scale(input.velocity, dt));
        input.targetPosition = Vector3Add(
            input.targetPosition, Vector3Scale(input.targetVelocity, dt));
        elapsed += dt;
    }
    assert(guidance.arrived);
    assert(elapsed >= 30.0f && elapsed <= 60.0f);
    assert(Vector3Distance(guidance.velocity, input.targetVelocity) < 0.0001f);
}

int main(void)
{
    TestRelativeSpeedClamp();
    TestApproachIsFrameRateIndependent();
    TestSurfaceHandling();
    TestSurfaceBraking();
    TestSurfaceMomentumAndDrag();
    TestMovingTargetGuidanceAndBraking();
    TestInvalidInputs();
    TestCircularOrbitTracksMovingCenter();
    TestCircularOrbitHasNoLongTermRadiusDrift();
    TestCircularOrbitRejectsInvalidInputs();
    TestTypicalInterplanetaryPacing();
    puts("ship flight controller tests passed");
    return 0;
}
