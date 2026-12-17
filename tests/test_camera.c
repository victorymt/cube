/* Camera rig behavior is tested against a fake world query backend. The test
 * intentionally links no Player, Ship, interaction, or terrain implementation;
 * camera pose generation and multi-rig routing must stay independent of those
 * runtime owners. */
#include "gameplay/camera.h"
#include "gameplay/camera_distance.h"
#include "core/config.h"

#include "raymath.h"

#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>

static int testRenderDistance = 5;

int ChunksRenderDistance(void)
{
    return testRenderDistance;
}

typedef struct FakeCameraWorld {
    bool blockPositiveX;
    float rayHitDistance;
    bool hasRayHit;
    int pointQueries;
    int rayQueries;
    Vector3 lastRayDirection;
} FakeCameraWorld;

static bool FakePointInsideSolid(void *user, Vector3 point)
{
    FakeCameraWorld *world = user;
    world->pointQueries++;
    return world->blockPositiveX && point.x > 1.5f;
}

static bool FakeRaycastOcclusion(void *user, Vector3 origin, Vector3 direction,
                                 float maxDistance, float *outDistance)
{
    FakeCameraWorld *world = user;
    (void)origin;
    (void)maxDistance;
    world->rayQueries++;
    world->lastRayDirection = direction;
    if (!world->hasRayHit) return false;
    *outDistance = world->rayHitDistance;
    return true;
}

static CameraTargetView TargetView(Vector3 position, float yaw, float pitch)
{
    return (CameraTargetView){
        .valid = true,
        .position = position,
        .yaw = yaw,
        .pitch = pitch
    };
}

static void TestTargetViewValidation(void)
{
    ActorBody actor = {
        .position = { 1.0f, 2.0f, 3.0f },
        .velocity = { 0.25f, 0.0f, -0.25f },
        .yaw = 0.5f,
        .pitch = -0.25f,
        .onGround = true,
        .floating = true
    };
    CameraTargetView view;
    CameraTargetViewFromActor(&actor, &view);
    assert(CameraTargetViewIsValid(&view));
    assert(Vector3Distance(view.position, actor.position) == 0.0f);
    assert(view.yaw == actor.yaw && view.pitch == actor.pitch);
    assert(view.onGround && view.floating);

    actor.position.x = NAN;
    CameraTargetViewFromActor(&actor, &view);
    assert(!CameraTargetViewIsValid(&view));
    assert(!CameraTargetViewIsValid(NULL));
}

static void TestFirstPersonCameraUsesActorPose(void)
{
    CameraRig rig;
    CameraRigInitPlayer(&rig);
    CameraTargetView view = TargetView(
        (Vector3){ 4.0f, 6.0f, 8.0f }, 0.0f, 0.0f);
    rig.targetView = view;
    CameraRuntimeContext context = { 0 };
    FakeCameraWorld world = { 0 };
    CameraWorldOps ops = {
        .user = &world,
        .pointInsideSolid = FakePointInsideSolid,
        .raycastOcclusion = FakeRaycastOcclusion
    };

    assert(CameraUpdateRig(&rig, &context, &ops, 1.0f));
    Vector3 expectedEye = { 4.0f, 6.0f + EYE_HEIGHT, 8.0f };
    assert(Vector3Distance(rig.camera.position, expectedEye) < 1e-5f);
    Vector3 forward = Vector3Normalize(Vector3Subtract(rig.camera.target,expectedEye));
    assert(Vector3Distance(forward,(Vector3){0,0,1}) < 1e-5f);
    rig.targetView.position = (Vector3){-446850.46875f,310720.0f,243288.859375f};
    rig.targetView.yaw = .5f;
    rig.targetView.pitch = -.5f;
    assert(CameraUpdateRig(&rig, &context, &ops, 1.0f));
    forward = Vector3Normalize(Vector3Subtract(rig.camera.target,rig.camera.position));
    assert(Vector3Distance(forward,(Vector3){sinf(.5f)*cosf(.5f),-sinf(.5f),
                                               cosf(.5f)*cosf(.5f)}) < .00005f);
    rig.targetView = view;
    assert(CameraUpdateRig(&rig, &context, &ops, 1.0f));
    assert(rig.camera.up.y == 1.0f);
    assert(fabsf(rig.camera.fovy - CameraFovForHeight(expectedEye.y)) < 1e-5f);
    assert(world.rayQueries == 0);
}

static void TestThirdPersonCameraUsesOcclusionPort(void)
{
    CameraRig rig;
    CameraRigInitPlayer(&rig);
    rig.config.thirdPerson = true;
    rig.targetView = TargetView((Vector3){ 0.0f, 10.0f, 0.0f }, 0.0f, 0.0f);
    CameraRuntimeContext context = { 0 };
    FakeCameraWorld world = {
        .rayHitDistance = 2.4f,
        .hasRayHit = true
    };
    CameraWorldOps ops = {
        .user = &world,
        .pointInsideSolid = FakePointInsideSolid,
        .raycastOcclusion = FakeRaycastOcclusion
    };

    assert(CameraUpdateRig(&rig, &context, &ops, 0.0f));
    assert(world.rayQueries == 1);
    assert(Vector3Distance(world.lastRayDirection, (Vector3){ 0, 0, -1 }) <
           1e-5f);
    float expectedZ = -(2.4f - 0.25f);
    assert(fabsf(rig.camera.position.z - expectedZ) < 1e-5f);
    assert(fabsf(rig.camera.position.y - (10.0f + EYE_HEIGHT)) < 1e-5f);
}

static void TestWalkingKeepsEyeAndManualAim(void)
{
    CameraRig rig;
    CameraRigInitPlayer(&rig);
    rig.targetView = TargetView((Vector3){ 0 }, 0, 0);
    rig.targetView.onGround = true;
    rig.targetView.velocity.z = WALK_SPEED;
    CameraRuntimeContext context = { 0 };
    float maxRoll = 0, minRoll = 0;
    for (int i = 0; i < 60; ++i) {
        assert(CameraUpdateRig(&rig, &context, NULL, 1.0f / 60));
        maxRoll = fmaxf(maxRoll, rig.camera.up.x);
        minRoll = fminf(minRoll, rig.camera.up.x);
    }
    assert(maxRoll > 0.001f && minRoll < -0.001f);
    assert(maxRoll < 0.01f && minRoll > -0.01f);
    float walkFov = rig.camera.fovy;
    assert(walkFov > CAMERA_MIN_FOV + 0.5f);
    rig.targetView.velocity.z = SPRINT_SPEED;
    rig.targetView.pitch = -0.37f;
    rig.targetView.yaw = 1.2f;
    for (int i = 0; i < 60; ++i) {
        assert(CameraUpdateRig(&rig, &context, NULL, 1.0f / 60));
        assert(Vector3Distance(rig.camera.position,
                               (Vector3){ 0, EYE_HEIGHT, 0 }) < 1e-5f);
        Vector3 aim = Vector3Normalize(Vector3Subtract(rig.camera.target,
                                                       rig.camera.position));
        Vector3 expected = { sinf(1.2f) * cosf(-0.37f), sinf(-0.37f),
                             cosf(1.2f) * cosf(-0.37f) };
        assert(Vector3Distance(aim, expected) < 1e-5f);
    }
    assert(rig.camera.fovy > walkFov + 1.0f);
    assert(rig.camera.fovy <= CAMERA_MIN_FOV + 4.01f);
    Camera3D paused = rig.camera;
    assert(CameraUpdateRig(&rig, &context, NULL, 0));
    assert(Vector3Distance(rig.camera.up, paused.up) < 1e-6f);
    assert(rig.camera.fovy == paused.fovy);
    rig.targetView.velocity.z = 0;
    for (int i = 0; i < 60; ++i)
        assert(CameraUpdateRig(&rig, &context, NULL, 1.0f / 60));
    assert(fabsf(rig.camera.fovy - CAMERA_MIN_FOV) < 0.001f);
    assert(Vector3Distance(rig.camera.up, (Vector3){ 0, 1, 0 }) < 1e-5f);
}

static float LandingPulse(float fallSpeed, int steps)
{
    CameraRig rig;
    CameraRigInitPlayer(&rig);
    CameraRuntimeContext context = { 0 };
    rig.targetView = TargetView((Vector3){ 0 }, 0, 0);
    rig.targetView.velocity.y = -fallSpeed;
    assert(CameraUpdateRig(&rig, &context, NULL, 0.016f));
    assert(rig.camera.fovy == CAMERA_MIN_FOV);
    rig.targetView.onGround = true;
    rig.targetView.velocity.y = 0;
    for (int i = 0; i < steps; ++i)
        assert(CameraUpdateRig(&rig, &context, NULL, 0.1f / steps));
    float pulse = CAMERA_MIN_FOV - rig.camera.fovy;
    for (int i = 0; i < 60; ++i)
        assert(CameraUpdateRig(&rig, &context, NULL, 1.0f / 60));
    assert(fabsf(rig.camera.fovy - CAMERA_MIN_FOV) < 0.001f);
    return pulse;
}

static void TestLandingPulseAndModeIsolation(void)
{
    assert(LandingPulse(1, 6) == 0);
    float normal = LandingPulse(7, 6);
    assert(normal > 0.5f && normal < LandingPulse(30, 6));
    assert(LandingPulse(300, 6) < 2.3f);
    assert(fabsf(normal - LandingPulse(7, 3)) < 0.001f);
    assert(fabsf(normal - LandingPulse(7, 12)) < 0.001f);

    CameraRig rig;
    CameraRigInitPlayer(&rig);
    rig.targetView = TargetView((Vector3){ 0 }, 0, 0);
    rig.targetView.velocity.z = SPRINT_SPEED;
    rig.targetView.onGround = true;
    CameraRuntimeContext context = { 0 };
    assert(CameraUpdateRig(&rig, &context, NULL, 0.1f));
    assert(rig.camera.fovy > CAMERA_MIN_FOV);
    context.playerInWater = true;
    assert(CameraUpdateRig(&rig, &context, NULL, 0.1f));
    assert(rig.camera.fovy == CAMERA_MIN_FOV && rig.camera.up.x == 0);
    context.playerInWater = false;
    rig.targetView.floating = true;
    assert(CameraUpdateRig(&rig, &context, NULL, 1));
    assert(rig.camera.fovy == CAMERA_MIN_FOV && rig.camera.up.x == 0);
    rig.targetView.floating = false;
    context.shipDriving = context.shipCruising = true;
    assert(CameraUpdateRig(&rig, &context, NULL, 1));
    assert(rig.camera.fovy == CAMERA_MIN_FOV + 12 && rig.camera.up.x == 0);
    context = (CameraRuntimeContext){ .inSpace = true };
    assert(CameraUpdateRig(&rig, &context, NULL, 1));
    assert(rig.camera.fovy == CAMERA_MIN_FOV && rig.camera.position.y == 0);
    context = (CameraRuntimeContext){ 0 };
    rig.config.useHeightFov = false;
    rig.config.fovDegrees = 53;
    assert(CameraUpdateRig(&rig, &context, NULL, 1));
    assert(rig.camera.fovy == 53);
    rig.targetView.velocity.z = NAN;
    assert(CameraUpdateRig(&rig, &context, NULL, NAN));
    assert(rig.camera.fovy == 53 && rig.camera.up.x == 0);
}

static void TestOcclusionRetractsImmediatelyAndReleasesSmoothly(void)
{
    CameraRig rig;
    CameraRigInitPlayer(&rig);
    rig.config.thirdPerson = true;
    rig.targetView = TargetView((Vector3){ 0 }, 0, 0);
    CameraRuntimeContext context = { 0 };
    FakeCameraWorld world = { 0 };
    CameraWorldOps ops = { .user = &world, .raycastOcclusion = FakeRaycastOcclusion };
    assert(CameraUpdateRig(&rig, &context, &ops, 0.016f));
    float full = -rig.camera.position.z;
    assert(full == rig.config.thirdPersonDistance);
    world.hasRayHit = true;
    world.rayHitDistance = 0.05f;
    assert(CameraUpdateRig(&rig, &context, &ops, 0.016f));
    assert(rig.camera.position.z == 0);
    world.hasRayHit = false;
    assert(CameraUpdateRig(&rig, &context, &ops, 0));
    assert(rig.camera.position.z == 0);
    float previous = 0;
    for (int i = 0; i < 60; ++i) {
        assert(CameraUpdateRig(&rig, &context, &ops, 1.0f / 60));
        float current = -rig.camera.position.z;
        assert(current > previous && current <= full);
        if (i == 0) assert(current < full * 0.4f);
        previous = current;
    }
    assert(previous > full - 0.001f);
    world.hasRayHit = true;
    world.rayHitDistance = 0.8f;
    assert(CameraUpdateRig(&rig, &context, &ops, 0.016f));
    assert(-rig.camera.position.z < 0.8f);
    world.hasRayHit = false;
    rig.targetView.position.x = 1000;
    assert(CameraUpdateRig(&rig, &context, &ops, 0.016f));
    assert(-rig.camera.position.z == full);
}

static void TestCameraCollisionAndInvalidDesired(void)
{
    FakeCameraWorld world = { .blockPositiveX = true };
    CameraWorldOps ops = {
        .user = &world,
        .pointInsideSolid = FakePointInsideSolid
    };
    Vector3 pivot = { 0.5f, 2.0f, 0.5f };
    Vector3 resolved = CameraResolvePosition(
        &ops, pivot, (Vector3){ 2.5f, 2.0f, 0.5f });
    assert(resolved.x <= 1.5f + 1e-5f);
    assert(world.pointQueries >= 2);

    Vector3 invalid = { NAN, 2.0f, 0.5f };
    resolved = CameraResolvePosition(&ops, pivot, invalid);
    assert(Vector3Distance(resolved, pivot) == 0.0f);
    assert(Vector3Distance(
        CameraResolvePosition(NULL, pivot, (Vector3){ 9, 8, 7 }),
        (Vector3){ 9, 8, 7 }) == 0.0f);
}

static void TestInvalidTargetHoldsLastPose(void)
{
    CameraRig rig;
    CameraRigInitPlayer(&rig);
    rig.targetView = TargetView((Vector3){ 1.0f, 2.0f, 3.0f }, 0.0f, 0.0f);
    CameraRuntimeContext context = { 0 };
    assert(CameraUpdateRig(&rig, &context, NULL, 1.0f));
    Camera3D last = rig.camera;

    CameraTargetViewInvalid(&rig.targetView);
    assert(!CameraUpdateRig(&rig, &context, NULL, 1.0f));
    assert(!rig.targetValid);
    assert(Vector3Distance(rig.camera.position, last.position) == 0.0f);
    assert(Vector3Distance(rig.camera.target, last.target) == 0.0f);
    assert(rig.camera.fovy == last.fovy);
}

static void TestManagerRoutesIndependentRigs(void)
{
    CameraManager manager;
    CameraManagerInit(&manager);
    CameraViewConfig entityConfig = {
        .thirdPerson = false,
        .useHeightFov = false,
        .fovDegrees = 65.0f,
        .targetHeight = 0.75f,
        .thirdPersonDistance = 4.0f
    };
    int entitySlot = CameraManagerAdd(&manager, &entityConfig,
                                      CameraEntityTarget(7, 42u));
    assert(entitySlot == 1);
    assert(CameraManagerSetRenderRig(&manager, (unsigned)entitySlot));
    assert(CameraManagerSetInteractionRig(&manager, 0u));

    CameraTargetView playerView = TargetView(
        (Vector3){ 1.0f, 2.0f, 3.0f }, 0.0f, 0.0f);
    CameraTargetView entityView = TargetView(
        (Vector3){ 15.0f, 4.0f, 20.0f }, 1.0f, 0.2f);
    CameraManagerSetTargetView(&manager, 0u, &playerView);
    CameraManagerSetTargetView(&manager, 1u, &entityView);
    CameraRuntimeContext context = { 0 };
    CameraManagerUpdate(&manager, &context, NULL, 1.0f);

    const CameraRig *playerRig = &manager.rigs[0];
    const CameraRig *entityRig = &manager.rigs[1];
    assert(Vector3Distance(playerRig->camera.position,
                           (Vector3){ 1.0f, 2.0f + EYE_HEIGHT, 3.0f }) < 1e-5f);
    assert(fabsf(entityRig->camera.fovy - 65.0f) < 1e-5f);
    assert(CameraManagerRenderCamera(&manager) == &entityRig->camera);
    assert(CameraManagerInteractionCamera(&manager) == &playerRig->camera);
    assert(CameraManagerRenderRig(&manager) == entityRig);
    assert(CameraManagerInteractionRig(&manager) == playerRig);

    assert(CameraManagerBind(&manager, 1u, CameraEntityTarget(8, 99u)));
    assert(!manager.rigs[1].targetView.valid);
    assert(manager.rigs[1].target.entityIndex == 8 &&
           manager.rigs[1].target.entitySpawnSerial == 99u);
    assert(!CameraManagerBind(&manager, 1u, CameraEntityTarget(-1, 1u)));

    assert(CameraManagerRemove(&manager, 1u));
    assert(manager.count == 1u);
    assert(manager.renderRig == 0u);
    assert(manager.interactionRig == 0u);
    assert(!CameraManagerSetRenderRig(&manager, 2u));
    assert(CameraManagerAdd(&manager, NULL, CameraEntityTarget(-1, 1u)) < 0);
}

static void TestRebindingClearsFootMotion(void)
{
    CameraManager manager;
    CameraManagerInit(&manager);
    CameraTargetView view = TargetView((Vector3){ 0 }, 0, 0);
    view.onGround = true;
    view.velocity.z = SPRINT_SPEED;
    CameraRuntimeContext context = { 0 };
    CameraManagerSetTargetView(&manager, 0, &view);
    CameraManagerUpdate(&manager, &context, NULL, 0.1f);
    assert(manager.rigs[0].camera.fovy > CAMERA_MIN_FOV);
    assert(CameraManagerBind(&manager, 0, CameraEntityTarget(4, 21)));
    CameraManagerSetTargetView(&manager, 0, &view);
    CameraManagerUpdate(&manager, &context, NULL, 0.016f);
    assert(manager.rigs[0].camera.fovy == CAMERA_MIN_FOV);
    assert(manager.rigs[0].camera.up.x == 0);
    assert(CameraManagerBind(&manager, 0, CameraPlayerTarget()));
    view.velocity = (Vector3){ 0, -10, 0 };
    view.onGround = false;
    CameraManagerSetTargetView(&manager, 0, &view);
    CameraManagerUpdate(&manager, &context, NULL, 0.016f);
    CameraTargetViewInvalid(&view);
    CameraManagerSetTargetView(&manager, 0, &view);
    CameraManagerUpdate(&manager, &context, NULL, 0.016f);
    view = TargetView((Vector3){ 0 }, 0, 0);
    view.onGround = true;
    CameraManagerSetTargetView(&manager, 0, &view);
    CameraManagerUpdate(&manager, &context, NULL, 0.016f);
    assert(manager.rigs[0].camera.fovy == CAMERA_MIN_FOV);
}

static void TestTargetHandleIdentityIncludesSpawnSerial(void)
{
    CameraTargetHandle first = CameraEntityTarget(3, 10u);
    CameraTargetHandle same = CameraEntityTarget(3, 10u);
    CameraTargetHandle respawned = CameraEntityTarget(3, 11u);
    assert(CameraTargetEqual(first, same));
    assert(!CameraTargetEqual(first, respawned));
    assert(!CameraTargetEqual(CameraPlayerTarget(), first));
    assert(CameraTargetEqual(CameraPlayerTarget(), CameraPlayerTarget()));
}

static void TestDistancePoliciesAreSeparateEntryPoints(void)
{
    testRenderDistance = 5;
    assert(CameraRenderDistanceForHeight(-100.0f) == 5);
    assert(CameraStreamingDistanceForHeight(-100.0f) == 5);
    assert(CameraRenderDistanceForHeight(100.0f) == 7);
    assert(CameraStreamingDistanceForHeight(100.0f) == 7);

    testRenderDistance = MAX_RENDER_DISTANCE_CHUNKS;
    assert(CameraRenderDistanceForHeight(100.0f) ==
           MAX_RENDER_DISTANCE_CHUNKS);
}

int main(void)
{
    TestTargetViewValidation();
    TestFirstPersonCameraUsesActorPose();
    TestThirdPersonCameraUsesOcclusionPort();
    TestWalkingKeepsEyeAndManualAim();
    TestLandingPulseAndModeIsolation();
    TestOcclusionRetractsImmediatelyAndReleasesSmoothly();
    TestCameraCollisionAndInvalidDesired();
    TestInvalidTargetHoldsLastPose();
    TestManagerRoutesIndependentRigs();
    TestRebindingClearsFootMotion();
    TestTargetHandleIdentityIncludesSpawnSerial();
    TestDistancePoliciesAreSeparateEntryPoints();
    return 0;
}
