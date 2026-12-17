#include "gameplay/ship_flight_controller.h"

#include "raymath.h"

#include <math.h>

static bool ShipFlightVectorIsFinite(Vector3 value)
{
    return isfinite(value.x) && isfinite(value.y) && isfinite(value.z);
}

static float ShipFlightVectorLength(Vector3 value)
{
    return sqrtf(value.x * value.x + value.y * value.y + value.z * value.z);
}

static Vector3 ShipFlightVectorCross(Vector3 left, Vector3 right)
{
    return (Vector3){
        left.y * right.z - left.z * right.y,
        left.z * right.x - left.x * right.z,
        left.x * right.y - left.y * right.x
    };
}

Vector3 ShipFlightApproachVelocity(Vector3 velocity, Vector3 desiredVelocity,
                                   float acceleration, float deceleration,
                                   float dt)
{
    if (!ShipFlightVectorIsFinite(velocity) ||
        !ShipFlightVectorIsFinite(desiredVelocity) ||
        !isfinite(acceleration) || !isfinite(deceleration) ||
        !isfinite(dt) || acceleration < 0.0f || deceleration < 0.0f ||
        dt <= 0.0f) {
        return velocity;
    }

    Vector3 delta = Vector3Subtract(desiredVelocity, velocity);
    float distance = Vector3Length(delta);
    if (!(distance > 0.0f) || !isfinite(distance)) return desiredVelocity;

    float currentSpeed = Vector3Length(velocity);
    float desiredSpeed = Vector3Length(desiredVelocity);
    float rate = desiredSpeed >= currentSpeed ? acceleration : deceleration;
    float step = rate * dt;
    if (step >= distance) return desiredVelocity;
    return Vector3Add(velocity, Vector3Scale(delta, step / distance));
}

Vector3 ShipFlightClampRelativeVelocity(Vector3 velocity,
                                        Vector3 referenceVelocity,
                                        float maxSpeed)
{
    if (!ShipFlightVectorIsFinite(velocity) ||
        !ShipFlightVectorIsFinite(referenceVelocity) ||
        !isfinite(maxSpeed) || maxSpeed < 0.0f) {
        return velocity;
    }
    Vector3 relative = Vector3Subtract(velocity, referenceVelocity);
    float speed = Vector3Length(relative);
    if (!(speed > maxSpeed) || !(speed > 0.0f)) return velocity;
    return Vector3Add(referenceVelocity,
                      Vector3Scale(relative, maxSpeed / speed));
}

// The explorer's 12 tonne reference mass sets a tuning scale. The force
// ratios reproduce its existing 30 m/s² manual and 48 m/s² braking rates.
const ShipSurfaceDrive ShipExplorerDrive = {
    .massKg = 12000, .maneuverN = 360000, .cruiseN = 384000,
    .boostNPerMps = 660, .reverseN = 576000, .brakeNPerMps = 4000,
    .dragNPerMps = 780, .vectoring = 1
};

// Same hull and main engines, with 36 tonnes of payload and reduced
// authority on the lateral thrusters. Both drives fly through ShipHull.
const ShipSurfaceDrive ShipLadenDrive = {
    .massKg = 48000, .maneuverN = 360000, .cruiseN = 384000,
    .boostNPerMps = 660, .reverseN = 576000, .brakeNPerMps = 4000,
    .dragNPerMps = 780, .vectoring = .4f
};

typedef struct SurfaceBrake {
    float reverse, tau;
} SurfaceBrake;

// Use the same crossover between reverse thrust and speed-dependent braking
// in the actual controller and the navigation display. Zero tau disables it.
static bool SurfaceBrakeFor(const ShipSurfaceDrive *d, SurfaceBrake *brake)
{
    if (!d || !(d->massKg > 0 && isfinite(d->massKg)) ||
        !(d->maneuverN > 0 && isfinite(d->maneuverN)) ||
        !(d->cruiseN > 0 && isfinite(d->cruiseN)) ||
        !(d->reverseN > 0 && isfinite(d->reverseN)) ||
        !(d->boostNPerMps >= 0 && isfinite(d->boostNPerMps)) ||
        !(d->brakeNPerMps >= 0 && isfinite(d->brakeNPerMps)) ||
        !(d->dragNPerMps >= 0 && isfinite(d->dragNPerMps)) ||
        !(d->vectoring > 0 && d->vectoring <= 1)) return false;
    brake->reverse = d->reverseN / d->massKg;
    brake->tau = d->brakeNPerMps > 0 ? d->massKg / d->brakeNPerMps : 0;
    return brake->reverse > 0 && isfinite(brake->reverse) && isfinite(brake->tau) &&
           (brake->tau > 0 || d->brakeNPerMps == 0);
}

// Integrate v / max(reverse acceleration, v / time constant) over speed.
float ShipFlightStopDistance(const ShipSurfaceDrive *drive, float speed)
{
    SurfaceBrake brake;
    if (!SurfaceBrakeFor(drive, &brake) || !isfinite(speed) || speed <= 0) return 0;
    float threshold = brake.tau > 0 ? brake.reverse * brake.tau : speed;
    float slow = fminf(speed, threshold);
    float distance = slow * slow / (2 * brake.reverse) + brake.tau * (speed - slow);
    return isfinite(distance) ? distance : 0;
}

// Preserve longitudinal thrust while bounding the lateral impulse. The
// nose can turn immediately, but a heavy ship keeps drifting on its old path.
static Vector3 LimitVectoring(Vector3 velocity, Vector3 next, float lateralStep)
{
    Vector3 axis = Vector3Normalize(velocity);
    Vector3 delta = Vector3Subtract(next, velocity);
    Vector3 along = Vector3Scale(axis, Vector3DotProduct(axis, delta));
    Vector3 across = Vector3Subtract(delta, along);
    float length = Vector3Length(across);
    if (length <= lateralStep) return next;
    return Vector3Add(velocity, Vector3Add(along, Vector3Scale(across, lateralStep / length)));
}

bool ShipFlightSurfaceStep(const ShipSurfaceDrive *drive, const ShipSurfaceInput *input,
                           ShipBrakeCarry *carry, Vector3 *out)
{
    SurfaceBrake model;
    if (!SurfaceBrakeFor(drive, &model) || !input || !out ||
        !ShipFlightVectorIsFinite(input->velocity) ||
        (input->mode != SHIP_SURFACE_BRAKE && !ShipFlightVectorIsFinite(input->command)) ||
        !isfinite(input->dt) || input->dt < 0 ||
        !isfinite(input->density) || input->density < 0 ||
        !isfinite(input->speedLimit) || input->speedLimit <= 0) return false;

    Vector3 velocity = input->velocity;
    float limit = input->speedLimit, dt = input->dt;
    float speed = Vector3Length(velocity);
    float brake = model.tau > 0 ? fmaxf(model.reverse, speed / model.tau) : model.reverse;
    if (!isfinite(speed) || !isfinite(brake)) return false;
    Vector3 next;
    double remainder = 0;
    if (input->mode == SHIP_SURFACE_BRAKE) {
        // A weak drive can take tens of thousands of ticks to stop. Carry
        // rounding along the trajectory, independent of heading transport.
        if (carry) {
            if (!isfinite(carry->remainderMps)) return false;
            if (dt == 0) {
                *out = velocity;
                return true;
            }
            double target = fmax(0, speed + carry->remainderMps - (double)brake * dt);
            next = speed > 0 ? Vector3Scale(velocity, (float)(target / speed)) : Vector3Zero();
            if (speed > 0) remainder = target - Vector3Length(next);
        } else {
            next = ShipFlightApproachVelocity(velocity, Vector3Zero(), brake, brake, dt);
        }
    } else if (input->mode == SHIP_SURFACE_CRUISE) {
        Vector3 desired = ShipFlightClampRelativeVelocity(input->command, Vector3Zero(), limit);
        float accel = drive->cruiseN / drive->massKg + limit * (drive->boostNPerMps / drive->massKg);
        if (!isfinite(accel) || !isfinite(Vector3LengthSqr(input->command))) return false;
        next = ShipFlightApproachVelocity(velocity, desired, accel, brake, dt);
        if (drive->vectoring < 1 && speed > 0)
            next = LimitVectoring(velocity, next, drive->vectoring * accel * dt);
    } else if (input->mode == SHIP_SURFACE_MANEUVER) {
        if (Vector3LengthSqr(input->command) > 1.00001f) return false;
        float accel = drive->maneuverN / drive->massKg;
        next = Vector3Add(velocity, Vector3Scale(input->command, accel * dt));
        if (drive->vectoring < 1 && speed > 0)
            next = LimitVectoring(velocity, next, drive->vectoring * accel * dt);
        // A pilot leaving fast cruise coasts down to the manoeuvre envelope.
        float maneuver = 52 + limit * .025f;
        float cap = fmaxf(maneuver, speed - brake * dt);
        next = ShipFlightClampRelativeVelocity(next, Vector3Zero(), cap);
        next = Vector3Scale(next, expf(-(drive->dragNPerMps / drive->massKg) * input->density * dt));
    } else return false;
    if (!ShipFlightVectorIsFinite(next)) return false;
    if (carry && dt > 0) carry->remainderMps = remainder;
    *out = next;
    return true;
}

bool ShipFlightStepCircularOrbit(const ShipCircularOrbitInput *input,
                                 ShipCircularOrbitState *out)
{
    if (!out) return false;
    *out = (ShipCircularOrbitState){ 0 };
    if (!input || !ShipFlightVectorIsFinite(input->center) ||
        !ShipFlightVectorIsFinite(input->centerVelocity) ||
        !ShipFlightVectorIsFinite(input->position) ||
        !ShipFlightVectorIsFinite(input->normal) ||
        !isfinite(input->gravitationalParameter) ||
        input->gravitationalParameter <= 0.0f ||
        !isfinite(input->radius) || input->radius <= 0.0f ||
        !isfinite(input->dt) || input->dt < 0.0f) {
        return false;
    }

    Vector3 radial = Vector3Subtract(input->position, input->center);
    float radialLength = ShipFlightVectorLength(radial);
    if (!(radialLength > 0.000001f) || !isfinite(radialLength)) return false;
    radial = Vector3Scale(radial, 1.0f / radialLength);

    Vector3 normal = Vector3Subtract(
        input->normal,
        Vector3Scale(radial, Vector3DotProduct(input->normal, radial)));
    float normalLength = ShipFlightVectorLength(normal);
    if (!(normalLength > 0.000001f) || !isfinite(normalLength)) return false;
    normal = Vector3Scale(normal, 1.0f / normalLength);

    Vector3 tangent = ShipFlightVectorCross(normal, radial);
    float tangentLength = ShipFlightVectorLength(tangent);
    if (!(tangentLength > 0.000001f) || !isfinite(tangentLength)) return false;
    tangent = Vector3Scale(tangent, 1.0f / tangentLength);
    float speed = sqrtf(input->gravitationalParameter / input->radius);
    float angle = speed * input->dt / input->radius;
    if (!isfinite(speed) || !isfinite(angle)) return false;

    float cosine = cosf(angle);
    float sine = sinf(angle);
    Vector3 nextRadial = Vector3Add(Vector3Scale(radial, cosine),
                                    Vector3Scale(tangent, sine));
    Vector3 nextTangent = Vector3Add(Vector3Scale(radial, -sine),
                                     Vector3Scale(tangent, cosine));
    out->position = Vector3Add(input->center,
                               Vector3Scale(nextRadial, input->radius));
    out->velocity = Vector3Add(input->centerVelocity,
                               Vector3Scale(nextTangent, speed));
    out->radial = nextRadial;
    out->tangent = nextTangent;
    out->speed = speed;
    return ShipFlightVectorIsFinite(out->position) &&
           ShipFlightVectorIsFinite(out->velocity);
}

bool ShipFlightGuideToTarget(const ShipFlightGuidanceInput *input,
                             ShipFlightGuidance *out)
{
    if (!out) return false;
    *out = (ShipFlightGuidance){ 0 };
    if (!input || !ShipFlightVectorIsFinite(input->position) ||
        !ShipFlightVectorIsFinite(input->velocity) ||
        !ShipFlightVectorIsFinite(input->targetPosition) ||
        !ShipFlightVectorIsFinite(input->targetVelocity) ||
        !isfinite(input->safeDistance) || input->safeDistance < 0.0f ||
        !isfinite(input->arrivalTolerance) || input->arrivalTolerance < 0.0f ||
        !isfinite(input->maxSpeed) || input->maxSpeed <= 0.0f ||
        !isfinite(input->acceleration) || input->acceleration <= 0.0f ||
        !isfinite(input->deceleration) || input->deceleration <= 0.0f ||
        !isfinite(input->dt) || input->dt <= 0.0f) {
        return false;
    }

    Vector3 offset = Vector3Subtract(input->targetPosition, input->position);
    float distance = Vector3Length(offset);
    if (!isfinite(distance)) return false;
    Vector3 relativeVelocity = Vector3Subtract(input->velocity,
                                               input->targetVelocity);
    float relativeSpeed = Vector3Length(relativeVelocity);
    float gap = fmaxf(distance - input->safeDistance, 0.0f);
    Vector3 direction = distance > 0.000001f
        ? Vector3Scale(offset, 1.0f / distance)
        : Vector3Zero();
    float closingSpeed = Vector3DotProduct(relativeVelocity, direction);
    float brakingDistance = closingSpeed > 0.0f
        ? closingSpeed * closingSpeed / (2.0f * input->deceleration)
        : 0.0f;

    out->direction = direction;
    out->distance = distance;
    out->gap = gap;
    out->relativeSpeed = relativeSpeed;
    out->closingSpeed = closingSpeed;
    out->brakingDistance = brakingDistance;
    out->etaSeconds = closingSpeed > 0.001f
        ? gap / closingSpeed
        : gap / input->maxSpeed;
    out->arrived = gap <= input->arrivalTolerance || distance <= 0.000001f;
    if (out->arrived) {
        out->velocity = input->targetVelocity;
        return true;
    }

    float brakingSpeed = sqrtf(fmaxf(
        0.0f, 2.0f * input->deceleration *
                  fmaxf(gap - input->arrivalTolerance, 0.0f)));
    float frameSafeSpeed = gap / input->dt;
    out->desiredSpeed = fminf(input->maxSpeed,
                              fminf(brakingSpeed, frameSafeSpeed));
    Vector3 desiredRelativeVelocity = Vector3Scale(direction,
                                                   out->desiredSpeed);
    Vector3 nextRelativeVelocity = ShipFlightApproachVelocity(
        relativeVelocity, desiredRelativeVelocity,
        input->acceleration, input->deceleration, input->dt);
    out->velocity = Vector3Add(input->targetVelocity, nextRelativeVelocity);
    return ShipFlightVectorIsFinite(out->velocity);
}
