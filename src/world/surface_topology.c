#include "world/surface_topology.h"

#include "raymath.h"

#include <math.h>
#include <stdlib.h>

static float SurfaceClamp(float value, float low, float high)
{
    if (value < low) return low;
    if (value > high) return high;
    return value;
}

static Vector3 SurfaceCubePoint(SurfaceFace face, float s, float t)
{
    switch (face) {
        case SURFACE_FACE_POS_X: return (Vector3){ 1.0f, -t, -s };
        case SURFACE_FACE_NEG_X: return (Vector3){ -1.0f, -t, s };
        case SURFACE_FACE_POS_Y: return (Vector3){ s, 1.0f, t };
        case SURFACE_FACE_NEG_Y: return (Vector3){ s, -1.0f, -t };
        case SURFACE_FACE_POS_Z: return (Vector3){ s, -t, 1.0f };
        case SURFACE_FACE_NEG_Z: return (Vector3){ -s, -t, -1.0f };
        default: return Vector3Zero();
    }
}

static void SurfaceDirectionToFaceUv(Vector3 direction, SurfaceFace *outFace,
                                     float *outS, float *outT)
{
    float ax = fabsf(direction.x);
    float ay = fabsf(direction.y);
    float az = fabsf(direction.z);
    SurfaceFace face = SURFACE_FACE_POS_Z;
    float s = 0.0f;
    float t = 0.0f;

    if (ax >= ay && ax >= az && ax > 0.0f) {
        if (direction.x >= 0.0f) {
            face = SURFACE_FACE_POS_X;
            s = -direction.z / ax;
            t = -direction.y / ax;
        } else {
            face = SURFACE_FACE_NEG_X;
            s = direction.z / ax;
            t = -direction.y / ax;
        }
    } else if (ay >= az && ay > 0.0f) {
        if (direction.y >= 0.0f) {
            face = SURFACE_FACE_POS_Y;
            s = direction.x / ay;
            t = direction.z / ay;
        } else {
            face = SURFACE_FACE_NEG_Y;
            s = direction.x / ay;
            t = -direction.z / ay;
        }
    } else if (az > 0.0f) {
        if (direction.z >= 0.0f) {
            face = SURFACE_FACE_POS_Z;
            s = direction.x / az;
            t = -direction.y / az;
        } else {
            face = SURFACE_FACE_NEG_Z;
            s = -direction.x / az;
            t = -direction.y / az;
        }
    }

    if (outFace) *outFace = face;
    if (outS) *outS = SurfaceClamp(s, -1.0f, 1.0f);
    if (outT) *outT = SurfaceClamp(t, -1.0f, 1.0f);
}

static float SurfaceCellCoordinate(int coordinate)
{
    return ((float)coordinate + 0.5f) *
               (2.0f / (float)SURFACE_FACE_BLOCKS) -
           1.0f;
}

static int SurfaceCoordinateCell(float coordinate)
{
    float unit = (SurfaceClamp(coordinate, -1.0f, 1.0f) + 1.0f) * 0.5f;
    int cell = (int)floorf(unit * (float)SURFACE_FACE_BLOCKS);
    if (cell < 0) return 0;
    if (cell >= SURFACE_FACE_BLOCKS) return SURFACE_FACE_BLOCKS - 1;
    return cell;
}

static double WrapLongitude(double x)
{
    const double period = SURFACE_EQUATOR_BLOCKS;
    x = fmod(x, period);
    if (x >= period*.5) x -= period;
    if (x < -period*.5) x += period;
    return x;
}

bool SurfaceFaceIsValid(SurfaceFace face)
{
    return face >= SURFACE_FACE_POS_X && face < SURFACE_FACE_COUNT;
}

bool SurfaceAddressIsValid(SurfaceAddress address)
{
    return SurfaceFaceIsValid(address.face) && address.u >= 0 &&
           address.u < SURFACE_FACE_BLOCKS && address.v >= 0 &&
           address.v < SURFACE_FACE_BLOCKS;
}

bool SurfaceAddressEqual(SurfaceAddress a, SurfaceAddress b)
{
    return a.bodyId == b.bodyId && a.face == b.face && a.u == b.u &&
           a.v == b.v && a.radial == b.radial;
}

Vector3 SurfaceAddressDirection(SurfaceAddress address)
{
    if (!SurfaceAddressIsValid(address)) return Vector3Zero();
    float s = SurfaceCellCoordinate(address.u);
    float t = SurfaceCellCoordinate(address.v);
    return Vector3Normalize(SurfaceCubePoint(address.face, s, t));
}

SurfaceAddress SurfaceAddressFromDirection(uint32_t bodyId, Vector3 direction,
                                           int radial)
{
    if (!isfinite(direction.x) || !isfinite(direction.y) ||
        !isfinite(direction.z) || Vector3LengthSqr(direction) <= 0.0f) {
        return (SurfaceAddress){
            .bodyId = bodyId,
            .face = SURFACE_FACE_POS_Z,
            .u = SURFACE_FACE_BLOCKS / 2,
            .v = SURFACE_FACE_BLOCKS / 2,
            .radial = radial
        };
    }
    SurfaceFace face;
    float s;
    float t;
    SurfaceDirectionToFaceUv(direction, &face, &s, &t);
    return (SurfaceAddress){
        .bodyId = bodyId,
        .face = face,
        .u = SurfaceCoordinateCell(s),
        .v = SurfaceCoordinateCell(t),
        .radial = radial
    };
}

SurfaceAddress SurfaceAddressFromLatLon(uint32_t bodyId, float longitude,
                                        float latitude, int radial)
{
    if (!isfinite(longitude)) longitude = 0.0f;
    if (!isfinite(latitude)) latitude = 0.0f;
    latitude = SurfaceClamp(latitude, -PI * 0.5f, PI * 0.5f);
    float cosLatitude = cosf(latitude);
    return SurfaceAddressFromDirection(
        bodyId,
        (Vector3){ cosLatitude * cosf(longitude), sinf(latitude),
                   cosLatitude * sinf(longitude) },
        radial);
}

SurfaceMapPoint SurfaceCanonicalMapPoint(double x, double z, float *outNorthDirection)
{
    if (!isfinite(x)) x = 0;
    if (!isfinite(z)) z = 0;
    // Fold in metres. Converting a local displacement to a rounded angle
    // and back on every frame can move a stationary actor or lose a step.
    const double pole = SURFACE_POLE_TO_POLE_BLOCKS*.5;
    z = remainder(z, 4*pole);
    bool reflected = fabs(z) > pole;
    if (reflected) {
        z = copysign(2*pole-fabs(z), z);
        x += SURFACE_EQUATOR_BLOCKS*.5;
    }
    if (outNorthDirection) *outNorthDirection = reflected ? -1 : 1;
    return (SurfaceMapPoint){WrapLongitude(x), z};
}

SurfaceMapProjection SurfaceProjectMapCoordinates(double mapX, double mapZ)
{
    float sign;
    SurfaceMapPoint p = SurfaceCanonicalMapPoint(mapX, mapZ, &sign);
    return (SurfaceMapProjection){p.x / SURFACE_MAP_RADIUS, p.z / SURFACE_MAP_RADIUS, sign};
}

Vector2 SurfaceCanonicalMapPosition(float mapX, float mapZ,
                                    float *outNorthDirection)
{
    SurfaceMapPoint p = SurfaceCanonicalMapPoint(mapX, mapZ, outNorthDirection);
    return (Vector2){p.x, p.z};
}

SurfaceMapCell SurfaceCanonicalMapCell(float mapX, float mapZ)
{
    if (!isfinite(mapX)) mapX = 0.0f;
    if (!isfinite(mapZ)) mapZ = 0.0f;
    double x = floor((double)mapX);
    double z = floor((double)mapZ);
    const double circumference = SURFACE_EQUATOR_BLOCKS;
    const double poleToPole = SURFACE_POLE_TO_POLE_BLOCKS;
    const double pole = poleToPole * 0.5;
    const double latitudePeriod = poleToPole * 2.0;
    double phase = fmod(z + pole, latitudePeriod);
    if (phase < 0.0) phase += latitudePeriod;
    bool reflected = phase >= poleToPole;
    double canonicalZ = reflected
        ? latitudePeriod - 1.0 - phase - pole : phase - pole;
    double canonicalX = fmod(
        x + (reflected ? circumference * 0.5 : 0.0), circumference);
    if (canonicalX < 0.0) canonicalX += circumference;
    if (canonicalX >= circumference * 0.5) canonicalX -= circumference;
    return (SurfaceMapCell){ (int)canonicalX, (int)canonicalZ };
}

SurfaceSpatialKey SurfaceSpatialKeyFromMapCoordinates(
    uint32_t bodyId, float mapX, float mapZ, int radial)
{
    SurfaceMapCell cell = SurfaceCanonicalMapCell(mapX, mapZ);
    return (SurfaceSpatialKey){ bodyId, cell.x, cell.z, radial };
}

bool SurfaceSpatialKeyEqual(SurfaceSpatialKey a, SurfaceSpatialKey b)
{
    return a.bodyId == b.bodyId && a.mapX == b.mapX &&
           a.mapZ == b.mapZ && a.radial == b.radial;
}

bool SurfaceChunkKeyEqual(SurfaceChunkKey a, SurfaceChunkKey b)
{
    if (a.bodyId != b.bodyId) return false;
    for (int index = 0; index < 4; index++) {
        if (a.corners[index].x != b.corners[index].x ||
            a.corners[index].z != b.corners[index].z) {
            return false;
        }
    }
    return true;
}

SurfaceMapOffset SurfaceShortestMapOffset(float fromX, float fromZ,
                                          float toX, float toZ)
{
    SurfaceMapProjection from = SurfaceProjectMapCoordinates(fromX, fromZ);
    SurfaceMapProjection to = SurfaceProjectMapCoordinates(toX, toZ);
    double d = remainder(to.longitude-from.longitude, SURFACE_CIRCUMFERENCE_RADIANS);
    double ca = cos(from.latitude), sa = sin(from.latitude);
    double cb = cos(to.latitude), sb = sin(to.latitude);
    double east = cb*sin(d), north = ca*sb - sa*cb*cos(d);
    double tangent = hypot(east,north), dot = sa*sb + ca*cb*cos(d);
    double arc = atan2(tangent,dot) * SURFACE_RADIUS_BLOCKS;
    if (tangent > 1e-14) {
        east *= arc/tangent;
        north *= arc/tangent;
    } else if (dot < 0) {
        east = fabs(d) > 1e-14 ? copysign(arc,d) : 0;
        north = east ? 0 : arc;
    } else east = north = 0;
    return (SurfaceMapOffset){east, north*from.northDirection, to.northDirection};
}

uint32_t SurfaceCanonicalMapHash(uint32_t bodyId, float mapX, float mapZ,
                                 int radial)
{
    SurfaceSpatialKey key = SurfaceSpatialKeyFromMapCoordinates(
        bodyId, mapX, mapZ, radial);
    uint32_t hash = 2166136261u;
    hash = (hash ^ key.bodyId) * 16777619u;
    hash = (hash ^ (uint32_t)key.mapX) * 16777619u;
    hash = (hash ^ (uint32_t)key.mapZ) * 16777619u;
    hash = (hash ^ (uint32_t)key.radial) * 16777619u;
    hash ^= hash >> 15;
    return hash * 2246822519u;
}

bool SurfaceMapPointFromVector(SurfaceVector d, SurfaceMapPoint *out)
{
    if (!out || !isfinite(d.x) || !isfinite(d.y) || !isfinite(d.z)) return false;
    double horizontal = hypot(d.x,d.z);
    if (!horizontal && !d.y) return false;
    // atan2 retains polar distance when a normalized float Y rounds to one.
    double longitude = horizontal > 1e-12*fabs(d.y) ? atan2(d.z,d.x) : 0;
    *out = (SurfaceMapPoint){WrapLongitude(longitude*SURFACE_MAP_RADIUS),
                            atan2(d.y,horizontal)*SURFACE_MAP_RADIUS};
    return true;
}

bool SurfaceMapCoordinatesFromDirection(Vector3 direction, Vector2 *outMap)
{
    SurfaceMapPoint map;
    if (!outMap || !SurfaceMapPointFromVector((SurfaceVector){
            direction.x, direction.y, direction.z}, &map)) return false;
    *outMap = (Vector2){WrapLongitude((float)map.x), map.z};
    return true;
}

Vector3 SurfaceDirectionFromMapCoordinates(float mapX, float mapZ)
{
    SurfaceMapProjection projection = SurfaceProjectMapCoordinates(mapX, mapZ);
    double cosine = cos(projection.latitude);
    return (Vector3){cosine*cos(projection.longitude), sin(projection.latitude),
                     cosine*sin(projection.longitude)};
}

SurfaceAddress SurfaceAddressFromMapCoordinates(uint32_t bodyId, float x,
                                                float z, int radial)
{
    return SurfaceAddressFromDirection(bodyId, SurfaceDirectionFromMapCoordinates(x,z), radial);
}

bool SurfaceAddressCanonicalMapCell(SurfaceAddress address,
                                    SurfaceMapCell *outCell)
{
    if (!outCell || !SurfaceAddressIsValid(address)) return false;
    float longitude = 0.0f;
    float latitude = 0.0f;
    SurfaceAddressLatLon(address, &longitude, &latitude);
    int estimateX = (int)floorf(longitude *
        ((float)SURFACE_EQUATOR_BLOCKS / (2.0f * PI)));
    int estimateZ = (int)floorf(latitude *
        ((float)SURFACE_POLE_TO_POLE_BLOCKS / PI));
    int bestDistance = INT32_MAX;
    SurfaceMapCell best = SurfaceCanonicalMapCell(
        (float)estimateX, (float)estimateZ);
    bool found = false;
    for (int dz = -3; dz <= 3; dz++) {
        for (int dx = -3; dx <= 3; dx++) {
            SurfaceMapCell candidate = SurfaceCanonicalMapCell(
                (float)(estimateX + dx), (float)(estimateZ + dz));
            SurfaceAddress mapped = SurfaceAddressFromMapCoordinates(
                address.bodyId, (float)candidate.x, (float)candidate.z,
                address.radial);
            if (!SurfaceAddressEqual(mapped, address)) continue;
            int distance = abs(dx) + abs(dz);
            if (!found || distance < bestDistance ||
                (distance == bestDistance && candidate.z < best.z) ||
                (distance == bestDistance && candidate.z == best.z &&
                 candidate.x < best.x)) {
                best = candidate;
                bestDistance = distance;
                found = true;
            }
        }
    }
    if (!found) return false;
    *outCell = best;
    return true;
}

void SurfaceAddressLatLon(SurfaceAddress address, float *outLongitude,
                          float *outLatitude)
{
    Vector3 direction = SurfaceAddressDirection(address);
    if (outLongitude) *outLongitude = atan2f(direction.z, direction.x);
    if (outLatitude) {
        *outLatitude = atan2f(direction.y, hypotf(direction.x, direction.z));
    }
}

SurfaceAddress SurfaceAddressOffset(SurfaceAddress address, int deltaU,
                                    int deltaV, int deltaRadial)
{
    if (!SurfaceAddressIsValid(address)) return address;
    float step = 2.0f / (float)SURFACE_FACE_BLOCKS;
    float s = SurfaceCellCoordinate(address.u) + (float)deltaU * step;
    float t = SurfaceCellCoordinate(address.v) + (float)deltaV * step;
    SurfaceAddress moved = SurfaceAddressFromDirection(
        address.bodyId, SurfaceCubePoint(address.face, s, t),
        address.radial + deltaRadial);
    return moved;
}

static void SetFrameOrigin(SurfaceFrame *frame, double x, double y, double z, int radial)
{
    double scale = (SURFACE_RADIUS_BLOCKS+(double)radial)/sqrt(x*x+y*y+z*z);
    frame->preciseOrigin = (SurfaceVector){x*scale,y*scale,z*scale};
    frame->origin = (Vector3){x*scale,y*scale,z*scale};
}

SurfaceFrame SurfaceFrameAt(SurfaceAddress anchor)
{
    SurfaceFrame frame = { .anchor = anchor };
    if (!SurfaceAddressIsValid(anchor)) return frame;
    Vector3 p = SurfaceCubePoint(anchor.face, SurfaceCellCoordinate(anchor.u),
                                SurfaceCellCoordinate(anchor.v));
    // The projected V derivative is the face axis projected onto the tangent
    // plane. Finite differences of neighboring unit vectors lose precision on
    // large faces and twist section-local meshes near the corners.
    Vector3 north = Vector3Subtract(SurfaceCubePoint(anchor.face,0,-1),
                                    SurfaceCubePoint(anchor.face,0,0));
    frame.up = Vector3Normalize(p);
    frame.east = Vector3Normalize(Vector3CrossProduct(north,frame.up));
    frame.north = Vector3Normalize(Vector3CrossProduct(frame.up,frame.east));
    SetFrameOrigin(&frame,p.x,p.y,p.z,anchor.radial);
    return frame;
}

SurfaceFrame SurfaceFrameAtMapCoordinates(uint32_t bodyId, double mapX,
                                          double mapZ, int radial)
{
    SurfaceMapProjection p = SurfaceProjectMapCoordinates(mapX,mapZ);
    double sl = sin(p.longitude), cl = cos(p.longitude);
    double st = sin(p.latitude), ct = cos(p.latitude);
    SurfaceFrame frame = {
        .east = {-sl, 0, cl},
        .north = {-st*cl*p.northDirection, ct*p.northDirection, -st*sl*p.northDirection},
        .up = {ct*cl, st, ct*sl}
    };
    frame.anchor = SurfaceAddressFromDirection(bodyId, frame.up, radial);
    SetFrameOrigin(&frame,ct*cl,st,ct*sl,radial);
    return frame;
}

SurfaceFrame SurfaceLocalFrameAtOffset(float offsetX, float offsetZ,
                                       int radial)
{
    if (!isfinite(offsetX)) offsetX = 0.0f;
    if (!isfinite(offsetZ)) offsetZ = 0.0f;

    float distance = sqrtf(offsetX * offsetX + offsetZ * offsetZ);
    if (distance < 0.0001f) {
        return (SurfaceFrame){
            .preciseOrigin = {0,radial,0},
            .origin = { 0.0f, (float)radial, 0.0f },
            .east = { 1.0f, 0.0f, 0.0f },
            .north = { 0.0f, 0.0f, 1.0f },
            .up = { 0.0f, 1.0f, 0.0f }
        };
    }

    float tangentX = offsetX / distance;
    float tangentZ = offsetZ / distance;
    double angle = (double)distance / SURFACE_RADIUS_BLOCKS;
    double sinAngle = sin(angle);
    double cosAngle = cos(angle);
    Vector3 radialTangent = {
        tangentX * cosAngle, -sinAngle, tangentZ * cosAngle
    };
    Vector3 azimuthTangent = { -tangentZ, 0.0f, tangentX };
    Vector3 up = {
        tangentX * sinAngle, cosAngle, tangentZ * sinAngle
    };
    double radius = SURFACE_RADIUS_BLOCKS + (double)radial;
    SurfaceVector p = {tangentX*sinAngle*radius, cosAngle*radius-SURFACE_RADIUS_BLOCKS,
                       tangentZ*sinAngle*radius};
    SurfaceFrame frame = {
        .preciseOrigin = p,
        .origin = {p.x,p.y,p.z},
        .east = Vector3Subtract(
            Vector3Scale(radialTangent, tangentX),
            Vector3Scale(azimuthTangent, tangentZ)),
        .north = Vector3Add(
            Vector3Scale(radialTangent, tangentZ),
            Vector3Scale(azimuthTangent, tangentX)),
        .up = up
    };
    return frame;
}

Vector3 SurfaceFrameLocalToPlanet(const SurfaceFrame *frame, Vector3 local)
{
    if (!frame) return local;
    Vector3 planet = frame->origin;
    planet = Vector3Add(planet, Vector3Scale(frame->east, local.x));
    planet = Vector3Add(planet, Vector3Scale(frame->up, local.y));
    return Vector3Add(planet, Vector3Scale(frame->north, local.z));
}

Vector3 SurfaceFramePlanetToLocal(const SurfaceFrame *frame, Vector3 planet)
{
    if (!frame) return planet;
    Vector3 offset = Vector3Subtract(planet, frame->origin);
    return (Vector3){ Vector3DotProduct(offset, frame->east),
                      Vector3DotProduct(offset, frame->up),
                      Vector3DotProduct(offset, frame->north) };
}

Vector3 SurfaceFrameRelativePoint(const SurfaceFrame *frame, SurfaceVector planet)
{
    Vector3 offset = {planet.x-frame->preciseOrigin.x, planet.y-frame->preciseOrigin.y,
                      planet.z-frame->preciseOrigin.z};
    return (Vector3){Vector3DotProduct(offset,frame->east), Vector3DotProduct(offset,frame->up),
                     Vector3DotProduct(offset,frame->north)};
}

Vector3 SurfaceFrameTransformPoint(const SurfaceFrame *from,
                                   const SurfaceFrame *to, Vector3 point)
{
    if (!from || !to) return SurfaceFramePlanetToLocal(to,SurfaceFrameLocalToPlanet(from,point));
    return Vector3Add(SurfaceFrameRelativePoint(to,from->preciseOrigin),
                      SurfaceFrameTransformVector(from,to,point));
}

Vector3 SurfaceFrameTransformVector(const SurfaceFrame *from,
                                    const SurfaceFrame *to, Vector3 vector)
{
    if (!from || !to) return vector;
    Vector3 planet = Vector3Add(Vector3Scale(from->east, vector.x),
                                Vector3Scale(from->up, vector.y));
    planet = Vector3Add(planet, Vector3Scale(from->north, vector.z));
    return (Vector3){ Vector3DotProduct(planet, to->east),
                      Vector3DotProduct(planet, to->up),
                      Vector3DotProduct(planet, to->north) };
}

Matrix SurfacePatchTransform(SurfaceAddress reference,
                             Vector3 referenceLocalOrigin,
                             SurfaceAddress patch, int radialBase)
{
    if (!SurfaceAddressIsValid(reference) ||
        !SurfaceAddressIsValid(patch) || reference.bodyId != patch.bodyId) {
        return MatrixIdentity();
    }
    reference.radial = 0;
    patch.radial = radialBase;
    SurfaceFrame referenceFrame = SurfaceFrameAt(reference);
    SurfaceFrame patchFrame = SurfaceFrameAt(patch);
    Vector3 east = SurfaceFrameTransformVector(
        &patchFrame, &referenceFrame, (Vector3){ 1.0f, 0.0f, 0.0f });
    Vector3 up = SurfaceFrameTransformVector(
        &patchFrame, &referenceFrame, (Vector3){ 0.0f, 1.0f, 0.0f });
    Vector3 north = SurfaceFrameTransformVector(
        &patchFrame, &referenceFrame, (Vector3){ 0.0f, 0.0f, 1.0f });
    Vector3 origin = Vector3Add(
        SurfaceFrameRelativePoint(&referenceFrame, patchFrame.preciseOrigin),
        referenceLocalOrigin);
    return (Matrix){
        .m0 = east.x, .m1 = east.y, .m2 = east.z,
        .m4 = up.x, .m5 = up.y, .m6 = up.z,
        .m8 = north.x, .m9 = north.y, .m10 = north.z,
        .m12 = origin.x, .m13 = origin.y, .m14 = origin.z,
        .m15 = 1.0f
    };
}

Matrix SurfacePatchTransformAtMap(
    uint32_t bodyId, Vector2 referenceMap, Vector3 referenceLocalOrigin,
    Vector2 patchMap, int radialBase)
{
    SurfaceFrame referenceFrame = SurfaceFrameAtMapCoordinates(
        bodyId, referenceMap.x, referenceMap.y, 0);
    SurfaceFrame patchFrame = SurfaceFrameAtMapCoordinates(
        bodyId, patchMap.x, patchMap.y, radialBase);
    Vector3 east = SurfaceFrameTransformVector(
        &patchFrame, &referenceFrame, (Vector3){ 1.0f, 0.0f, 0.0f });
    Vector3 up = SurfaceFrameTransformVector(
        &patchFrame, &referenceFrame, (Vector3){ 0.0f, 1.0f, 0.0f });
    Vector3 north = SurfaceFrameTransformVector(
        &patchFrame, &referenceFrame, (Vector3){ 0.0f, 0.0f, 1.0f });
    Vector3 origin = Vector3Add(
        SurfaceFrameRelativePoint(&referenceFrame, patchFrame.preciseOrigin),
        referenceLocalOrigin);
    return (Matrix){
        .m0 = east.x, .m1 = east.y, .m2 = east.z,
        .m4 = up.x, .m5 = up.y, .m6 = up.z,
        .m8 = north.x, .m9 = north.y, .m10 = north.z,
        .m12 = origin.x, .m13 = origin.y, .m14 = origin.z,
        .m15 = 1.0f
    };
}
