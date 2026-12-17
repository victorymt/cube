#ifndef VOXELCRAFT_PLAYER_CLIMB_H
#define VOXELCRAFT_PLAYER_CLIMB_H

#include "gameplay/player_motion_simulation.h"

#include <math.h>

/* Ground mode only. Use the held controls, so a jump can catch a wall and
 * releasing either control gives gravity back on the very next tick. */
static inline bool PlayerClimbVelocity(ActorBody *body, const PlayerMotionIntent *intent,
                                       const WorldEnvironmentSample *environment,
                                       const PlayerWorldOps *world)
{
    if (intent->forward <= 0 || intent->vertical == 0 ||
        environment->water.feetSubmerged || !world->wallGrip) return false;
    ActorWallGrip grip = world->wallGrip(world->user, body);
    if (grip == ACTOR_GRIP_NONE) return false;

    // Maintain pressure against the wall. The ordinary collision sweep stops
    // that component until the feet are high enough to step onto the ledge.
    float forward = 1.8f * fminf(1, intent->forward);
    float side = 1.2f * fmaxf(-1, fminf(1, intent->strafe));
    float x = sinf(body->yaw), z = cosf(body->yaw);
    float ascent = grip == ACTOR_GRIP_LADDER ? 3.2f : 1.8f;
    body->velocity = (Vector3){
        x * forward - z * side,
        intent->vertical > 0 ? ascent : -1.5f,
        z * forward + x * side
    };
    body->onGround = false;
    return true;
}

#endif
