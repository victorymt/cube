/* Verify the nested deck transforms required by V10.3 in todo/17-world-foundations.md.
 * Scope includes dock rotation, surface transport and precision near a shared origin.
 * Compare velocities with hand calculations and finite differences. Reject bad trees.
 * Does not cover collision response or integration between simulation ticks.
 */
#include "world/moving_frame.h"

#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void Near(SurfaceVector a, SurfaceVector b, double error)
{
    assert(SurfaceVectorLength(SurfaceVectorSubtract(a, b)) <= error);
}

static void SameMotion(MovingPose a, MovingPose b)
{
    Near(a.basis.origin, b.basis.origin, 1e-10);
    Near(a.basis.right, b.basis.right, 1e-12);
    Near(a.basis.up, b.basis.up, 1e-12);
    Near(a.basis.forward, b.basis.forward, 1e-12);
    Near(a.velocity, b.velocity, 1e-10);
    Near(a.angularVelocity, b.angularVelocity, 1e-12);
}

static void TestStationTransfer(void)
{
    // A station arm 300 m from its spin axis carries the dock at 30 m/s.
    // The ship rolls around its own X axis while its airlock extends.
    const size_t root = MOVING_FRAME_ROOT;
    MovingFrame frames[] = {
        {root, {{{1000,10,-4}, {0,1,0}, {-1,0,0}, {0,0,1}}, {50,-10,1}, {0,0,.1}}},
        {0, {{{300,0,0}, {1,0,0}, {0,0,1}, {0,-1,0}}, {0,2,0}, {.2,0,0}}}
    };
    MovingPose player = MovingPoseAt((SurfaceVector){2,3,4});
    player.velocity = (SurfaceVector){1,2,3};
    player.angularVelocity = (SurfaceVector){0,.4,0};
    MovingPose world, station;
    assert(MovingPoseTransform(frames, 2, 1, root, &player, &world));
    SameMotion(world, (MovingPose){
        {{1004,312,-1}, {0,1,0}, {0,0,1}, {1,0,0}}, {21.4,-8.6,2.2}, {0,.2,.5}});
    assert(MovingPoseTransform(frames, 2, root, 0, &world, &station));
    SameMotion(station, (MovingPose){
        {{302,-4,3}, {1,0,0}, {0,0,1}, {0,-1,0}}, {1,-1.6,1.2}, {.2,0,.4}});
    assert(MovingPoseTransform(frames, 2, 0, 1, &station, &station));
    SameMotion(station, player);
    assert(MovingPoseTransform(frames, 2, root, 1, &world, &world));
    SameMotion(world, player);
}

static void TestSiblingPrecision(void)
{
    // At this distance a trip through the system origin would erase a step.
    MovingFrame frames[] = {
        {MOVING_FRAME_ROOT, MovingPoseAt((SurfaceVector){1e18,0,0})},
        {0, MovingPoseAt((SurfaceVector){1000,0,0})},
        {0, MovingPoseAt((SurfaceVector){1001,0,0})}
    };
    frames[0].pose.velocity.x = 1e18;
    frames[1].pose.velocity.x = 1.5;
    frames[2].pose.velocity.x = 2;
    MovingPose walker = MovingPoseAt((SurfaceVector){1.001,0,0});
    walker.velocity.x = .51;
    MovingPose other;
    assert(MovingPoseTransform(frames, 3, 1, 2, &walker, &other));
    Near(other.basis.origin, (SurfaceVector){.001,0,0}, 1e-12);
    Near(other.velocity, (SurfaceVector){.01,0,0}, 1e-12);
    assert(MovingPoseTransform(frames, 3, 2, 1, &other, &other));
    SameMotion(walker, other);
}

static void TestSurfaceTransport(void)
{
    // Compare the predicted velocity at the end of a 1 km deck to the
    // displacement of that point under the existing great-circle motion.
    SurfacePose pose;
    SurfaceBasis basis;
    assert(SurfacePoseFromGeographic(7, .73, 1.54, 3200, -.32, .4, &pose));
    assert(SurfacePoseBasis(&pose, &basis));
    pose.velocity = SurfaceVectorAdd(SurfaceVectorScale(basis.forward, 310),
                                     SurfaceVectorScale(basis.up, 12));
    MovingFrame deck = {.parent = MOVING_FRAME_ROOT};
    assert(MovingPoseFromSurface(&pose, 0, &deck.pose));
    MovingPose door = MovingPoseAt((SurfaceVector){7,2,500});
    MovingPose planet;
    assert(MovingPoseTransform(&deck, 1, 0, MOVING_FRAME_ROOT, &door, &planet));
    Vector3 offset = {7,2,500};
    Near(planet.basis.origin, SurfacePointFromLocal(&basis, offset), 1e-10);
    const double dt = 1e-3;
    SurfacePose before, after;
    SurfaceBasis a, b;
    assert(SurfacePoseDisplace(&pose, 0, -310*dt, -12*dt, &before));
    assert(SurfacePoseDisplace(&pose, 0, 310*dt, 12*dt, &after));
    assert(SurfacePoseBasis(&before, &a) && SurfacePoseBasis(&after, &b));
    SurfaceVector delta = SurfaceVectorSubtract(SurfacePointFromLocal(&b, offset),
                                                 SurfacePointFromLocal(&a, offset));
    Near(planet.velocity, SurfaceVectorScale(delta, .5/dt), 1e-7);
    assert(MovingPoseTransform(&deck, 1, MOVING_FRAME_ROOT, 0, &planet, &planet));
    SameMotion(planet, door);
    assert(MovingPoseFromSurface(&pose, .03, &deck.pose));
    assert(MovingPoseTransform(&deck, 1, 0, MOVING_FRAME_ROOT, &door, &planet));
    Near(SurfaceVectorSubtract(planet.velocity, SurfaceVectorScale(delta, .5/dt)),
         SurfaceVectorSubtract(SurfaceVectorScale(basis.right, 15),
                               SurfaceVectorScale(basis.forward, .21)), 1e-7);
}

static void TestRejections(void)
{
    MovingPose input = MovingPoseAt((SurfaceVector){1,2,3});
    MovingPose out = input;
    MovingFrame chain[MOVING_FRAME_MAX_DEPTH+1];
    const size_t n = MOVING_FRAME_MAX_DEPTH+1, root = MOVING_FRAME_ROOT;
    for (size_t i = 0; i < n; ++i) chain[i] = (MovingFrame){i ? i-1 : root, input};
    MovingPose deep;
    assert(MovingPoseTransform(chain, n, n-2, root, &input, &deep));
    assert(!MovingPoseTransform(chain, n, n-1, root, &input, &out));
    assert(!MovingPoseTransform(chain, n, root, n, &input, &out));
    assert(!MovingPoseTransform(NULL, n, root, 0, &input, &out));
    assert(!MovingPoseTransform(chain, n, root, 0, NULL, &out));
    assert(!MovingPoseTransform(chain, n, root, 0, &input, NULL));
    chain[0].parent = 2;
    assert(!MovingPoseTransform(chain, n, 0, 1, &input, &out));
    chain[0].parent = 0;
    assert(!MovingPoseTransform(chain, n, 0, 0, &input, &out));
    chain[0].parent = n;
    assert(!MovingPoseTransform(chain, n, 0, root, &input, &out));
    chain[0].parent = root;
    chain[0].pose.basis.forward.z = -1;
    assert(!MovingPoseTransform(chain, n, root, 0, &input, &out));
    chain[0].pose = input;
    chain[0].pose.basis.up.x = .01;
    assert(!MovingPoseTransform(chain, n, 1, root, &input, &out));
    chain[0].pose = input;
    chain[0].pose.angularVelocity.z = INFINITY;
    assert(!MovingPoseTransform(chain, n, root, 1, &input, &out));
    chain[0].pose.angularVelocity.z = DBL_MAX;
    assert(!MovingPoseTransform(chain, n, 0, root, &input, &out));
    MovingPose bad = input;
    bad.velocity.y = NAN;
    assert(!MovingPoseTransform(NULL, 0, root, root, &bad, &out));
    SurfacePose surface = {0};
    assert(!MovingPoseFromSurface(&surface, 0, &out));
    assert(SurfacePoseFromGeographic(1, 0, 0, 0, 0, 0, &surface));
    assert(!MovingPoseFromSurface(&surface, NAN, &out));
    assert(memcmp(&input, &out, sizeof input) == 0);
}

int main(void)
{
    TestStationTransfer();
    TestSiblingPrecision();
    TestSurfaceTransport();
    TestRejections();
    puts("moving frames: dock transfer, rotating decks, local precision and invalid paths passed");
    return 0;
}
