#include "gameplay/player_motion_simulation.h"

#include "core/config.h"
#include "gameplay/player_climb.h"

#include "raymath.h"

#include <math.h>
#include <stddef.h>

static bool PlayerMotionVectorIsFinite(Vector3 value)
{
    return isfinite(value.x) && isfinite(value.y) && isfinite(value.z);
}

static bool PlayerMotionProfileIsValid(const PlayerMotionProfile *profile)
{
    return profile &&
        isfinite(profile->ground.walkSpeed) && profile->ground.walkSpeed >= 0.0f &&
        isfinite(profile->ground.sprintSpeed) && profile->ground.sprintSpeed >= 0.0f &&
        isfinite(profile->ground.jumpSpeed) && profile->ground.jumpSpeed >= 0.0f &&
        isfinite(profile->ground.minGravityScale) &&
        isfinite(profile->ground.maxGravityScale) &&
        profile->ground.minGravityScale > 0.0f &&
        profile->ground.maxGravityScale >= profile->ground.minGravityScale &&
        isfinite(profile->ground.maxFallSpeed) &&
        profile->ground.maxFallSpeed > 0.0f &&
        isfinite(profile->water.walkSpeed) && profile->water.walkSpeed >= 0.0f &&
        isfinite(profile->water.sprintSpeed) && profile->water.sprintSpeed >= 0.0f &&
        isfinite(profile->water.verticalSpeed) &&
        profile->water.verticalSpeed >= 0.0f &&
        isfinite(profile->water.maxVerticalSpeed) &&
        profile->water.maxVerticalSpeed >= profile->water.verticalSpeed &&
        isfinite(profile->water.horizontalResponse) &&
        profile->water.horizontalResponse > 0.0f &&
        isfinite(profile->water.verticalResponse) &&
        profile->water.verticalResponse > 0.0f &&
        isfinite(profile->space.verticalInputAcceleration) &&
        profile->space.verticalInputAcceleration >= 0.0f &&
        isfinite(profile->space.verticalDamping) &&
        profile->space.verticalDamping >= 0.0f &&
        isfinite(profile->space.minVerticalSpeed) &&
        isfinite(profile->space.maxVerticalSpeed) &&
        profile->space.minVerticalSpeed <= profile->space.maxVerticalSpeed &&
        isfinite(profile->floatingVerticalSpeed) &&
        profile->floatingVerticalSpeed >= 0.0f;
}

static float PlayerMotionApproach(float current, float target, float dt,
                                  float response)
{
    if (!isfinite(current)) current = 0.0f;
    float amount = 1.0f - expf(-fmaxf(dt, 0.0f) * response);
    return current + (target - current) * amount;
}

static void PlayerMotionApplyLook(ActorBody *body, Vector2 lookDelta)
{
    body->yaw -= lookDelta.x * MOUSE_SENSITIVITY;
    body->pitch -= lookDelta.y * MOUSE_SENSITIVITY;
    body->pitch = Clamp(body->pitch, -1.45f, 1.45f);
}

static Vector3 PlayerMotionWish(const ActorBody *body,
                                const PlayerMotionIntent *intent)
{
    Vector3 forward = {
        sinf(body->yaw), 0.0f, cosf(body->yaw)
    };
    Vector3 right = {
        -cosf(body->yaw), 0.0f, sinf(body->yaw)
    };
    Vector3 wish = Vector3Add(
        Vector3Scale(forward, Clamp(intent->forward, -1.0f, 1.0f)),
        Vector3Scale(right, Clamp(intent->strafe, -1.0f, 1.0f)));
    if (Vector3LengthSqr(wish) > 0.0f) wish = Vector3Normalize(wish);
    return wish;
}

bool PlayerMotionModeSelect(const ActorBody *body,
                            const WorldEnvironmentSample *environment,
                            PlayerMotionMode *outMode)
{
    if (!body || !environment || !outMode ||
        !isfinite(body->position.x) || !isfinite(body->position.y) ||
        !isfinite(body->position.z) ||
        !PlayerMotionVectorIsFinite(environment->water.flowVelocity)) {
        return false;
    }
    bool swimming = environment->water.bodySubmerged ||
                    environment->water.eyesSubmerged;
    if (environment->gravity.inSpace) *outMode = PLAYER_MOTION_SPACE;
    else if (body->floating) *outMode = PLAYER_MOTION_FLOATING;
    else if (swimming) *outMode = PLAYER_MOTION_WATER;
    else *outMode = PLAYER_MOTION_GROUND;
    return true;
}

// Forward strokes follow the view beyond a small level-swimming band. Back
// and side strokes stay level, and the dedicated dive/rise keys take priority.
static Vector3 PlayerSwimStroke(const ActorBody *body,
                                const PlayerMotionIntent *intent)
{
    float forward = Clamp(intent->forward, -1.0f, 1.0f);
    float side = Clamp(intent->strafe, -1.0f, 1.0f);
    float up = Clamp(intent->vertical, -1.0f, 1.0f);
    if (forward > 0.0f && up == 0.0f) {
        float pitch = body->pitch - Clamp(body->pitch, -0.18f, 0.18f);
        up = forward * sinf(pitch);
        forward *= cosf(pitch);
    }
    float sine = sinf(body->yaw), cosine = cosf(body->yaw);
    Vector3 stroke = { forward * sine - side * cosine, up,
                       forward * cosine + side * sine };
    if (Vector3LengthSqr(stroke) > 1.0f) stroke = Vector3Normalize(stroke);
    return stroke;
}

// A swimmer can push off against a low bank when holding rise and steering
// into it. Both the lift and the destination must fit the upright collider.
static bool PlayerSwimCanExit(const ActorBody *body, Vector3 stroke,
                              const PlayerWorldOps *world, float landingY)
{
    if (!world->overlaps || stroke.y <= 0.0f) return false;
    stroke.y = 0.0f;
    if (Vector3LengthSqr(stroke) < 0.01f) return false;
    Vector3 ahead = Vector3Add(body->position,
        Vector3Scale(Vector3Normalize(stroke), PLAYER_RADIUS + 0.05f));
    if (!world->overlaps(world->user, ahead, false)) return false;
    Vector3 raised = body->position;
    raised.y = ahead.y = landingY;
    return !world->overlaps(world->user, raised, false) &&
           !world->overlaps(world->user, ahead, false);
}

static bool PlayerMotionSimulateWater(
    ActorBody *body, const PlayerMotionIntent *intent,
    const PlayerWaterMotionProfile *profile, const PlayerWorldOps *world,
    const WorldEnvironmentSample *environment, float dt)
{
    const WorldWaterSample *water = &environment->water;
    if (!isfinite(water->surfaceY)) return false;
    Vector3 stroke = PlayerSwimStroke(body, intent);
    float speed = intent->sprint ? profile->sprintSpeed : profile->walkSpeed;
    Vector3 target = Vector3Add(water->flowVelocity, (Vector3){
        stroke.x * speed, stroke.y * profile->verticalSpeed, stroke.z * speed
    });

    // A damped spring brings resting eyes 20 cm above the local surface.
    // A level stroke holds depth underwater. Relaxing restores buoyancy.
    float depth = water->surfaceY - body->position.y;
    float trim = depth - (EYE_HEIGHT - 0.20f);
    float lift = Clamp(trim * profile->verticalResponse * 0.25f, -1.0f, 0.85f);
    float effort = water->eyesSubmerged ? Vector3Length(stroke) : fabsf(stroke.y);
    target.y += lift * (1.0f - fminf(effort, 1.0f));

    body->velocity.x = PlayerMotionApproach(
        body->velocity.x, target.x, dt, profile->horizontalResponse);
    body->velocity.z = PlayerMotionApproach(
        body->velocity.z, target.z, dt, profile->horizontalResponse);
    body->velocity.y = PlayerMotionApproach(
        body->velocity.y, target.y, dt, profile->verticalResponse);
    // As the torso clears the water, strokes lose purchase. Taper the ascent
    // before the walking threshold to prevent repeated jumps on held Space.
    float clearance = fmaxf(0.0f, depth - PLAYER_HEIGHT * 0.60f);
    float ascent = fminf(profile->maxVerticalSpeed,
                         clearance * fminf(profile->verticalResponse, 1.0f / dt));
    body->velocity.y = Clamp(body->velocity.y, -profile->maxVerticalSpeed, ascent);
    float bankY = water->surfaceY + 0.32f;
    if (intent->vertical > 0.0f && !water->eyesSubmerged && depth < 1.15f &&
        PlayerSwimCanExit(body, stroke, world, bankY)) {
        float gravity = fmaxf(0.0f, -environment->gravity.acceleration.y);
        body->velocity.y = sqrtf(2.0f * gravity * (bankY - body->position.y));
    }
    if (body->velocity.y > 0.0f) body->onGround = false;
    return true;
}

static void PlayerMotionSimulateSpace(
    ActorBody *body, const PlayerMotionIntent *intent,
    const PlayerMotionProfile *profile,
    const WorldEnvironmentSample *environment, float dt)
{
    Vector3 wish = PlayerMotionWish(body, intent);
    float speed = intent->sprint
        ? profile->ground.sprintSpeed : profile->ground.walkSpeed;
    body->velocity.x = wish.x * speed;
    body->velocity.z = wish.z * speed;
    body->velocity = Vector3Add(
        body->velocity,
        Vector3Scale(environment->gravity.acceleration, dt));
    body->velocity.y -= body->velocity.y *
        profile->space.verticalDamping * dt;
    body->velocity.y += Clamp(intent->vertical, -1.0f, 1.0f) *
        profile->space.verticalInputAcceleration * dt;
    body->velocity.y = Clamp(
        body->velocity.y, profile->space.minVerticalSpeed,
        profile->space.maxVerticalSpeed);
}

static void PlayerMotionSimulateFloating(
    ActorBody *body, const PlayerMotionIntent *intent,
    const PlayerMotionProfile *profile)
{
    Vector3 wish = PlayerMotionWish(body, intent);
    float speed = intent->sprint
        ? profile->ground.sprintSpeed : profile->ground.walkSpeed;
    body->velocity.x = wish.x * speed;
    body->velocity.z = wish.z * speed;
    body->velocity.y = Clamp(intent->vertical, -1.0f, 1.0f) *
        profile->floatingVerticalSpeed;
}

bool PlayerMotionStep(
    const ActorBody *body,
    const PlayerMotionIntent *intent,
    const PlayerMotionProfile *profile,
    const PlayerWorldOps *world,
    double simulationTime,
    float dt,
    PlayerMotionResult *out)
{
    ActorBody bodySnapshot = { 0 };
    bool haveBody = body != NULL;
    if (haveBody) bodySnapshot = *body;
    if (out) *out = (PlayerMotionResult){ 0 };
    if (!haveBody) return false;
    body = &bodySnapshot;
    if (!intent || !PlayerMotionProfileIsValid(profile) ||
        !world || !world->move || !world->sampleEnvironment || !out ||
        !isfinite(simulationTime) || !isfinite(dt) || dt <= 0.0f ||
        !PlayerMotionVectorIsFinite(body->position) ||
        !PlayerMotionVectorIsFinite(body->velocity) ||
        !isfinite(body->yaw) || !isfinite(body->pitch) ||
        !isfinite(intent->forward) || !isfinite(intent->strafe) ||
        !isfinite(intent->vertical) || !isfinite(intent->lookDelta.x) ||
        !isfinite(intent->lookDelta.y)) {
        return false;
    }

    WorldEnvironmentSample environment = {
        .gravity = { .gravityScale = 1.0f }
    };
    if (!world->sampleEnvironment(
            world->user, body->position, simulationTime, &environment)) {
        return false;
    }

    ActorBody working = *body;
    if (intent->toggleFloating) {
        working.floating = !working.floating;
        working.velocity.y = 0.0f;
        working.onGround = false;
    }
    PlayerMotionApplyLook(&working, intent->lookDelta);

    PlayerMotionMode mode = PLAYER_MOTION_GROUND;
    if (!PlayerMotionModeSelect(&working, &environment, &mode)) return false;

    bool jumped = false;
    if (mode == PLAYER_MOTION_GROUND &&
        PlayerClimbVelocity(&working, intent, &environment, world)) {
        const ActorMotionRequest request = {.delta = Vector3Scale(working.velocity, dt)};
        if (!world->move(world->user, &working, &request)) return false;
    } else if (mode == PLAYER_MOTION_GROUND) {
        const ActorLocomotionIntent groundIntent = {
            .forward = intent->forward,
            .strafe = intent->strafe,
            .sprint = intent->sprint,
            .jump = intent->jump
        };
        ActorLocomotionResult ground;
        if (!ActorGroundLocomotionStep(&working, &groundIntent, &profile->ground,
                                       &environment, world, dt, &ground)) return false;
        working = ground.body;
        jumped = ground.jumped;
    } else {
        if (mode == PLAYER_MOTION_WATER) {
            if (!PlayerMotionSimulateWater(
                    &working, intent, &profile->water, world, &environment, dt)) {
                return false;
            }
        } else if (mode == PLAYER_MOTION_SPACE) {
            PlayerMotionSimulateSpace(&working, intent, profile, &environment, dt);
        } else {
            PlayerMotionSimulateFloating(&working, intent, profile);
        }
        const ActorMotionRequest request = {
            .delta = Vector3Scale(working.velocity, dt),
            .canStepUp = working.onGround && !working.floating
        };
        if (!world->move(world->user, &working, &request)) return false;
    }

    WorldEnvironmentSample movedEnvironment = environment;
    (void)world->sampleEnvironment(
        world->user, working.position, simulationTime, &movedEnvironment);
    *out = (PlayerMotionResult){
        .body = working,
        .mode = mode,
        .moved = Vector3DistanceSqr(body->position, working.position) > 0.0f,
        .jumped = jumped,
        .feetInWater = movedEnvironment.water.feetSubmerged
    };
    return true;
}
