#include "gameplay/ship_internal.h"
#include "gameplay/ship_save.h"
#include "core/config.h"

#include <math.h>
#include <string.h>

// V32. Keep fuel first. Runtime navigation handles, location pointers and
// pending key presses are deliberately reconstructed after a load.
enum {
    PILOT = 1, ASSIST = 2, CRUISE = 4, BRAKING = 8, PARKED = 16
};

static bool ValidFlight(float fuel, unsigned flags, float speed, double travelled)
{
    return isfinite(fuel) && fuel>=0 && fuel<=SHIP_MAX_FUEL &&
        flags<32 && isfinite(speed) && speed>=0 && speed<=3200 &&
        isfinite(travelled) && travelled>=0 &&
        (!(flags & (CRUISE|BRAKING)) || (flags & PILOT)) &&
        !((flags & CRUISE) && (flags & BRAKING)) &&
        ((flags & CRUISE) || speed==0);
}

static bool ValidDock(const LandedHull *hull)
{
    return !hull->feet.bodyId && SurfacePoseIsValid(&hull->feet) &&
        SurfacePoseAltitude(&hull->feet)>=SURFACE_MIN_Y &&
        SurfacePoseAltitude(&hull->feet)<=400000 && isfinite(hull->yaw);
}

bool ShipSaveState(FILE *file)
{
    const LandedHull *hull=WorldStoredHull();
    // Test payloads last one flight. On restore the explorer must brake
    // before the pilot starts a fresh cruise with the lighter dynamics.
    bool stopOnLoad=ShipAutomaticFlight() || shipRuntime.laden;
    bool cruise=shipRuntime.driving && WorldFlightActive() &&
                shipRuntime.driveMode==SHIP_DRIVE_MANUAL_CRUISE && !stopOnLoad;
    uint8_t flags=(shipRuntime.driving ? PILOT : 0) |
                  (shipRuntime.flightAssist ? ASSIST : 0) | (cruise ? CRUISE : 0) |
                  ((ShipSurfaceBraking() || stopOnLoad) ? BRAKING : 0) |
                  (hull ? PARKED : 0);
    float speed=cruise ? shipRuntime.cruiseSetSpeed : 0;
    uint32_t counts[]={shipRuntime.contacts,shipRuntime.waits};
    if (!file || !ValidFlight(shipRuntime.fuel,flags,speed,shipRuntime.travelled) ||
        (hull && !ValidDock(hull)) ||
        fwrite(&shipRuntime.fuel,sizeof(float),1,file)!=1 ||
        fwrite("FLIGHT01",8,1,file)!=1 || fwrite(&flags,1,1,file)!=1 ||
        fwrite(&speed,sizeof(speed),1,file)!=1 ||
        fwrite(&shipRuntime.travelled,sizeof(double),1,file)!=1 ||
        fwrite(counts,sizeof(counts),1,file)!=1) return false;
    if (!hull) return true;
    SurfaceVector p=hull->feet.position, n=hull->feet.heading;
    double basis[]={p.x,p.y,p.z,n.x,n.y,n.z};
    return fwrite(basis,sizeof(basis),1,file)==1 && fwrite(&hull->yaw,sizeof(float),1,file)==1;
}

bool ShipReadState(FILE *file, ShipSaveRecord *out)
{
    char magic[8];
    uint8_t flags;
    uint32_t counts[2];
    float fuel,speed;
    double travelled;
    if (!file || !out || fread(&fuel,sizeof(fuel),1,file)!=1 ||
        fread(magic,8,1,file)!=1 || memcmp(magic,"FLIGHT01",8) ||
        fread(&flags,1,1,file)!=1 || fread(&speed,sizeof(speed),1,file)!=1 ||
        fread(&travelled,sizeof(travelled),1,file)!=1 ||
        fread(counts,sizeof(counts),1,file)!=1 ||
        !ValidFlight(fuel,flags,speed,travelled)) return false;
    LandedHull hull={.size=ShipHull};
    if (flags & PARKED) {
        double v[6];
        if (fread(v,sizeof(v),1,file)!=1 || fread(&hull.yaw,sizeof(float),1,file)!=1)
            return false;
        hull.feet.position=(SurfaceVector){v[0],v[1],v[2]};
        hull.feet.heading=(SurfaceVector){v[3],v[4],v[5]};
        if (!ValidDock(&hull)) return false;
    }
    *out=(ShipSaveRecord){
        .hull=hull, .travelled=travelled, .fuel=fuel, .speed=speed,
        .contacts=counts[0], .waits=counts[1], .flags=flags
    };
    return true;
}

void ShipInstallState(const ShipSaveRecord *record)
{
    if (!record) return;
    uint8_t flags=record->flags;
    ShipReset();
    shipRuntime.fuel=record->fuel;
    shipRuntime.driving=(flags & PILOT)!=0;
    shipRuntime.flightAssist=(flags & ASSIST)!=0;
    shipRuntime.braking=(flags & BRAKING)!=0;
    if (flags & CRUISE) {
        shipRuntime.driveMode=SHIP_DRIVE_MANUAL_CRUISE;
        shipRuntime.cruiseSetSpeed=shipRuntime.targetSpeed=record->speed;
    }
    shipRuntime.travelled=record->travelled;
    shipRuntime.contacts=record->contacts;
    shipRuntime.waits=record->waits;
    if (flags & PARKED) WorldInstallLandedHull(&record->hull);
}

bool ShipLoadState(FILE *file)
{
    ShipSaveRecord record;
    if (!ShipReadState(file, &record)) return false;
    ShipInstallState(&record);
    return true;
}
