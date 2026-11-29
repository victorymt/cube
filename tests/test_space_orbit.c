#include "space/space_orbit.h"
#include "space/space_units.h"

#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static double VectorLength(Vector3 value)
{
    return sqrt((double)value.x * value.x + (double)value.y * value.y +
                (double)value.z * value.z);
}

static Vector3 VectorSubtract(Vector3 left, Vector3 right)
{
    return (Vector3){ left.x - right.x, left.y - right.y,
                      left.z - right.z };
}

static Vector3 VectorScale(Vector3 value, double scale)
{
    return (Vector3){ (float)((double)value.x * scale),
                      (float)((double)value.y * scale),
                      (float)((double)value.z * scale) };
}

static Vector3 VectorCross(Vector3 left, Vector3 right)
{
    return (Vector3){
        left.y * right.z - left.z * right.y,
        left.z * right.x - left.x * right.z,
        left.x * right.y - left.y * right.x
    };
}

static void AssertRelative(double actual, double expected, double tolerance)
{
    double scale = fmax(fabs(expected), 1e-12);
    assert(fabs(actual - expected) <= tolerance * scale);
}

static void TestInvalidOrbit(void)
{
    SpaceKeplerState state;
    assert(!SpaceKeplerOrbitIsValid(NULL));
    assert(!SpaceKeplerStateAtTime(NULL, 0.0, &state));

    SpaceKeplerOrbit orbit = {
        .semiMajorAxisKm = SPACE_UNITS_ASTRONOMICAL_UNIT_KM,
        .centralMassKg = SPACE_UNITS_SOLAR_MASS_KG,
        .eccentricity = 0.1
    };
    assert(SpaceKeplerOrbitIsValid(&orbit));
    assert(!SpaceKeplerStateAtTime(&orbit, NAN, &state));
    orbit.eccentricity = 1.0;
    assert(!SpaceKeplerOrbitIsValid(&orbit));
    assert(!SpaceKeplerStateAtTime(&orbit, 0.0, &state));
    assert(!SpaceKeplerStateAtTime(&orbit, 0.0, NULL));

    orbit.eccentricity = 0.1;
    orbit.semiMajorAxisKm = 1.0e100;
    state.positionGame = (Vector3){ 1.0f, 2.0f, 3.0f };
    state.velocityGame = (Vector3){ 4.0f, 5.0f, 6.0f };
    assert(!SpaceKeplerStateAtTime(&orbit, 0.0, &state));
    assert(state.positionGame.x == 0.0f && state.positionGame.y == 0.0f &&
           state.positionGame.z == 0.0f && state.velocityGame.x == 0.0f &&
           state.velocityGame.y == 0.0f && state.velocityGame.z == 0.0f);
}

static void AssertOrbitProperties(const SpaceKeplerOrbit *orbit)
{
    assert(SpaceKeplerOrbitIsValid(orbit));
    double mu = SpaceUnitsGravitationalParameterKm(orbit->centralMassKg);
    double periodSeconds = SpaceUnitsKeplerPeriodSeconds(
        orbit->semiMajorAxisKm, orbit->centralMassKg);
    double periodGame = SpaceUnitsSecondsToGameTime(periodSeconds);
    double expectedEnergy = -mu / (2.0 * orbit->semiMajorAxisKm);
    double expectedAngularMomentum = sqrt(
        mu * orbit->semiMajorAxisKm *
        (1.0 - orbit->eccentricity * orbit->eccentricity));

    for (int sample = 0; sample < 64; sample++) {
        double time = periodGame * (double)sample / 64.0 + 0.375;
        SpaceKeplerState state;
        assert(SpaceKeplerStateAtTime(orbit, time, &state));

        double radiusKm = SpaceUnitsGameDistanceToKilometers(
            VectorLength(state.positionGame));
        double speedKmPerSecond = SpaceUnitsGameVelocityToKilometersPerSecond(
            VectorLength(state.velocityGame));
        double expectedSpeed = sqrt(mu *
            (2.0 / radiusKm - 1.0 / orbit->semiMajorAxisKm));
        AssertRelative(speedKmPerSecond, expectedSpeed, 0.000002);

        double energy = 0.5 * speedKmPerSecond * speedKmPerSecond -
                        mu / radiusKm;
        AssertRelative(energy, expectedEnergy, 0.000004);

        Vector3 angularMomentumGame = VectorCross(state.positionGame,
                                                   state.velocityGame);
        double angularMomentumKm = VectorLength(angularMomentumGame) *
            SPACE_UNITS_KILOMETERS_PER_GAME_DISTANCE *
            SPACE_UNITS_KILOMETERS_PER_GAME_DISTANCE /
            SPACE_UNITS_SECONDS_PER_GAME_TIME;
        AssertRelative(angularMomentumKm, expectedAngularMomentum, 0.000002);

        double dt = periodGame * 0.0002;
        SpaceKeplerState before;
        SpaceKeplerState after;
        assert(SpaceKeplerStateAtTime(orbit, time - dt, &before));
        assert(SpaceKeplerStateAtTime(orbit, time + dt, &after));
        Vector3 sampledVelocity = VectorScale(
            VectorSubtract(after.positionGame, before.positionGame),
            1.0 / (2.0 * dt));
        double velocityError = VectorLength(VectorSubtract(
            state.velocityGame, sampledVelocity));
        assert(velocityError / VectorLength(state.velocityGame) < 0.0003);
    }

    SpaceKeplerState initial;
    SpaceKeplerState complete;
    assert(SpaceKeplerStateAtTime(orbit, -17.25, &initial));
    assert(SpaceKeplerStateAtTime(orbit, -17.25 + periodGame, &complete));
    assert(VectorLength(VectorSubtract(initial.positionGame,
                                       complete.positionGame)) < 0.003);
    assert(VectorLength(VectorSubtract(initial.velocityGame,
                                       complete.velocityGame)) < 0.00003);

    SpaceKeplerState repeated;
    assert(SpaceKeplerStateAtTime(orbit, -17.25, &repeated));
    assert(memcmp(&initial, &repeated, sizeof(initial)) == 0);

    SpaceKeplerState largeTime;
    SpaceKeplerState repeatedLargeTime;
    assert(SpaceKeplerStateAtTime(orbit, DBL_MAX, &largeTime));
    assert(SpaceKeplerStateAtTime(orbit, DBL_MAX, &repeatedLargeTime));
    assert(memcmp(&largeTime, &repeatedLargeTime,
                  sizeof(largeTime)) == 0);
    assert(isfinite(largeTime.positionGame.x) &&
           isfinite(largeTime.positionGame.y) &&
           isfinite(largeTime.positionGame.z) &&
           isfinite(largeTime.velocityGame.x) &&
           isfinite(largeTime.velocityGame.y) &&
           isfinite(largeTime.velocityGame.z));
}

static void TestOrbitProperties(void)
{
    static const double eccentricities[] = { 0.0, 0.05, 0.35, 0.75 };
    for (int index = 0; index < 4; index++) {
        SpaceKeplerOrbit orbit = {
            .semiMajorAxisKm = SPACE_UNITS_ASTRONOMICAL_UNIT_KM *
                               (0.25 + 1.25 * index),
            .centralMassKg = SPACE_UNITS_SOLAR_MASS_KG *
                             (0.35 + 0.6 * index),
            .eccentricity = eccentricities[index],
            .inclinationRad = -0.6 + 0.37 * index,
            .longitudeAscendingNodeRad = 0.3 + 1.1 * index,
            .argumentPeriapsisRad = 0.7 + 0.8 * index,
            .meanAnomalyAtEpochRad = -2.4 + 1.5 * index
        };
        AssertOrbitProperties(&orbit);
    }
}

static void TestHighEccentricityOrbit(void)
{
    static const double eccentricities[] = {
        0.80, 0.95, 0.999, 0.999999, 0.9999999999999999
    };
    static const double phases[] = {
        -3.0, -0.001, -1.0e-9, 0.0, 1.0e-9, 0.001, 3.0
    };
    for (size_t eccentricityIndex = 0;
         eccentricityIndex < sizeof(eccentricities) / sizeof(eccentricities[0]);
         eccentricityIndex++) {
        for (size_t phaseIndex = 0;
             phaseIndex < sizeof(phases) / sizeof(phases[0]); phaseIndex++) {
            SpaceKeplerOrbit orbit = {
                .semiMajorAxisKm = SPACE_UNITS_ASTRONOMICAL_UNIT_KM,
                .centralMassKg = SPACE_UNITS_SOLAR_MASS_KG,
                .eccentricity = eccentricities[eccentricityIndex],
                .inclinationRad = 0.4,
                .longitudeAscendingNodeRad = -1.2,
                .argumentPeriapsisRad = 2.1,
                .meanAnomalyAtEpochRad = phases[phaseIndex]
            };
            SpaceKeplerState state;
            assert(SpaceKeplerStateAtTime(&orbit, 0.0, &state));
            assert(isfinite(state.positionGame.x) &&
                   isfinite(state.positionGame.y) &&
                   isfinite(state.positionGame.z) &&
                   isfinite(state.velocityGame.x) &&
                   isfinite(state.velocityGame.y) &&
                   isfinite(state.velocityGame.z));

            double mu = SpaceUnitsGravitationalParameterKm(
                orbit.centralMassKg);
            double radiusKm = SpaceUnitsGameDistanceToKilometers(
                VectorLength(state.positionGame));
            double speedKmPerSecond = SpaceUnitsGameVelocityToKilometersPerSecond(
                VectorLength(state.velocityGame));
            double expectedSpeed = sqrt(mu *
                (2.0 / radiusKm - 1.0 / orbit.semiMajorAxisKm));
            AssertRelative(speedKmPerSecond, expectedSpeed, 0.00005);
        }
    }
}

static void TestOrbitReconstruction(void)
{
    const SpaceKeplerOrbit orbits[] = {
        {
            .semiMajorAxisKm = 0.45 * SPACE_UNITS_ASTRONOMICAL_UNIT_KM,
            .centralMassKg = 1.7 * SPACE_UNITS_SOLAR_MASS_KG,
            .eccentricity = 0.0,
            .inclinationRad = 0.0,
            .longitudeAscendingNodeRad = 0.0,
            .argumentPeriapsisRad = 0.0,
            .meanAnomalyAtEpochRad = 1.3
        },
        {
            .semiMajorAxisKm = 1.8 * SPACE_UNITS_ASTRONOMICAL_UNIT_KM,
            .centralMassKg = 2.4 * SPACE_UNITS_SOLAR_MASS_KG,
            .eccentricity = 0.37,
            .inclinationRad = 0.28,
            .longitudeAscendingNodeRad = 1.1,
            .argumentPeriapsisRad = 2.2,
            .meanAnomalyAtEpochRad = 0.7
        },
        {
            .semiMajorAxisKm = 0.12 * SPACE_UNITS_ASTRONOMICAL_UNIT_KM,
            .centralMassKg = 0.9 * SPACE_UNITS_SOLAR_MASS_KG,
            .eccentricity = 0.76,
            .inclinationRad = -0.41,
            .longitudeAscendingNodeRad = 4.0,
            .argumentPeriapsisRad = 0.4,
            .meanAnomalyAtEpochRad = 5.5
        }
    };
    for (size_t i = 0; i < sizeof(orbits) / sizeof(orbits[0]); i++) {
        SpaceKeplerState state;
        SpaceKeplerOrbit reconstructed;
        SpaceKeplerState replay;
        assert(SpaceKeplerStateAtTime(&orbits[i], 37.25, &state));
        assert(SpaceKeplerOrbitFromState(
            &state, orbits[i].centralMassKg, &reconstructed));
        assert(SpaceKeplerStateAtTime(&reconstructed, 0.0, &replay));
        assert(VectorLength(VectorSubtract(state.positionGame,
                                           replay.positionGame)) < 0.001);
        assert(VectorLength(VectorSubtract(state.velocityGame,
                                           replay.velocityGame)) < 0.00001);
    }

    SpaceKeplerState retrograde = { .positionGame = {0,0,100}, .velocityGame = {1,0,0} };
    double speed = SpaceUnitsGameVelocityToKilometersPerSecond(1);
    double mass = SpaceUnitsGameDistanceToKilometers(100) * speed * speed /
                  SPACE_UNITS_GRAVITATIONAL_CONSTANT_KM3_KG_S2;
    for (int i = 0; i < 2; i++) {
        retrograde.velocityGame.x = i ? 0.8 : 1.0;
        SpaceKeplerOrbit orbit;
        SpaceKeplerState replay;
        assert(SpaceKeplerOrbitFromState(&retrograde, mass, &orbit));
        assert(SpaceKeplerStateAtTime(&orbit, 0, &replay));
        assert(VectorLength(VectorSubtract(retrograde.positionGame, replay.positionGame)) < 1e-4);
        assert(VectorLength(VectorSubtract(retrograde.velocityGame, replay.velocityGame)) < 1e-5);
    }
    SpaceKeplerState invalid = {
        .positionGame = { 340.0f, 0.0f, 0.0f },
        .velocityGame = { 1000.0f, 0.0f, 0.0f }
    };
    SpaceKeplerOrbit cleared;
    memset(&cleared, 0xa5, sizeof(cleared));
    assert(!SpaceKeplerOrbitFromState(
        &invalid, SPACE_UNITS_SOLAR_MASS_KG, &cleared));
    const SpaceKeplerOrbit zero = { 0 };
    assert(memcmp(&cleared, &zero, sizeof(cleared)) == 0);
}

int main(void)
{
    TestInvalidOrbit();
    TestOrbitProperties();
    TestHighEccentricityOrbit();
    TestOrbitReconstruction();
    puts("space orbit tests passed");
    return 0;
}
