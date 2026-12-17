#include "core/debug_control.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void TestDisabledControl(void)
{
    DebugControl control;
    DebugControlInitFds(&control, false, -1, -1);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_NONE);
    assert(!DebugControlReply(&control, "unused\n"));
}

static void TestLongReply(void)
{
    int outputPipe[2];
    assert(pipe(outputPipe) == 0);
    DebugControl control;
    DebugControlInitFds(&control, true, -1, outputPipe[1]);

    char payload[2049];
    memset(payload, 'x', sizeof(payload) - 1u);
    payload[sizeof(payload) - 1u] = '\0';
    assert(DebugControlReply(&control, "%s\n", payload));
    close(outputPipe[1]);

    char response[4096];
    ssize_t responseLength = read(outputPipe[0], response, sizeof(response));
    assert(responseLength == (ssize_t)strlen(payload) + 1);
    assert(memcmp(response, payload, strlen(payload)) == 0);
    assert(response[responseLength - 1] == '\n');
    close(outputPipe[0]);
}

static void TestCommandStream(void)
{
    int inputPipe[2];
    int outputPipe[2];
    assert(pipe(inputPipe) == 0);
    assert(pipe(outputPipe) == 0);

    DebugControl control;
    DebugControlInitFds(&control, true, inputPipe[0], outputPipe[1]);
    const char *commands =
        "\n START \r\nscreenshot\nstatus\npause on\npause off\nworld topology\nwater debug on\nwater debug through on\n"
        "water debug\nwater debug through\nwater debug off\nstream profile\n"
        "stream audit 3\n"
        "stream audit at 15 110 -252 4\nstream wait\nstream wait 45\n"
        "save\nload\nmap\n"
        "fluid inspect\nfluid inspect 1 72 -4\n"
        "fluid set 1 72 -4 127\nfluid step 25\n"
        "block inspect Coral Limestone\nblock set 17 81 -9 Glass\n"
        "block gallery -8 81 14\n"
        "cell inspect address 0 3 1032 10\n"
        "flora inspect Silver Birch\nflora sample 12 -9\n"
        "flora gallery -20 80 30\nflora near 48\n"
        "teleport 1.5 72.0 -4.25 3.14 -0.4\n"
        "look 1.25 -0.3\nlook delta -0.5 0.1\n"
        "input 1 -0.5 1 1 120\n"
        "mouse left\nmouse right\n"
        "ui click 640.5 557\n"
        "ui key i\n"
        "ship begin\nship enter\nship exit\nship input 0.75 -0.25 1 180\n"
        "ship exhaust 0.65\n"
        "ship dust\nship cruise 132.5\nship brake\n"
        "ship loadout laden\nship loadout explorer\n"
        "ship autopilot on\nship autopilot off\n"
        "ship land on\nship land off\n"
        "view third\nview first\nrender pick 640 360\nunknown\nquit\n";
    assert(write(inputPipe[1], commands, strlen(commands)) ==
           (ssize_t)strlen(commands));

    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_START);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_SCREENSHOT);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_STATUS);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_PAUSE);
    assert(control.pauseEnabled);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_PAUSE);
    assert(!control.pauseEnabled);
    assert(DebugControlPoll(&control) ==
           DEBUG_CONTROL_COMMAND_WORLD_TOPOLOGY);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_WATER_DEBUG);
    assert(control.waterDebugEnabled);
    assert(DebugControlPoll(&control) ==
           DEBUG_CONTROL_COMMAND_WATER_DEBUG_THROUGH);
    assert(control.waterDebugThrough);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_WATER_DEBUG);
    assert(!control.waterDebugEnabled);
    assert(DebugControlPoll(&control) ==
           DEBUG_CONTROL_COMMAND_WATER_DEBUG_THROUGH);
    assert(!control.waterDebugThrough);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_WATER_DEBUG);
    assert(!control.waterDebugEnabled);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_STREAM_PROFILE);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_STREAM_AUDIT);
    assert(control.streamAuditRadius == 3);
    assert(control.streamAuditUsePlayerPosition);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_STREAM_AUDIT);
    assert(!control.streamAuditUsePlayerPosition);
    assert(control.streamAuditX == 15 && control.streamAuditY == 110 &&
           control.streamAuditZ == -252);
    assert(control.streamAuditRadius == 4);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_STREAM_WAIT);
    assert(control.streamWaitFrames ==
           DEBUG_CONTROL_STREAM_WAIT_DEFAULT_FRAMES);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_STREAM_WAIT);
    assert(control.streamWaitFrames == 45u);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_SAVE);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_LOAD);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_MAP);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_FLUID_INSPECT);
    assert(control.fluidUsePlayerPosition);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_FLUID_INSPECT);
    assert(!control.fluidUsePlayerPosition);
    assert(control.fluidX == 1 && control.fluidY == 72 &&
           control.fluidZ == -4);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_FLUID_SET);
    assert(control.fluidVolume == 127u);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_FLUID_STEP);
    assert(control.fluidTicks == 25u);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_BLOCK_INSPECT);
    assert(strcmp(control.blockQuery, "coral limestone") == 0);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_BLOCK_SET);
    assert(control.blockSetX == 17 && control.blockSetY == 81 &&
           control.blockSetZ == -9);
    assert(strcmp(control.blockQuery, "glass") == 0);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_BLOCK_GALLERY);
    assert(control.blockGalleryX == -8 && control.blockGalleryY == 81 &&
           control.blockGalleryZ == 14);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_CELL_INSPECT);
    assert(control.cellInspectByAddress);
    assert(control.cellInspectFace == 0);
    assert(control.cellInspectX == 3 && control.cellInspectZ == 1032 &&
           control.cellInspectY == 10);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_FLORA_INSPECT);
    assert(strcmp(control.floraQuery, "silver birch") == 0);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_FLORA_SAMPLE);
    assert(control.floraSampleX == 12 && control.floraSampleZ == -9);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_FLORA_GALLERY);
    assert(control.floraGalleryX == -20 && control.floraGalleryY == 80 &&
           control.floraGalleryZ == 30);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_FLORA_NEAR);
    assert(control.floraNearbyRadius == 48u);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_TELEPORT);
    assert(control.teleport.x == 1.5f);
    assert(control.teleport.y == 72.0f);
    assert(control.teleport.z == -4.25f);
    assert(control.teleport.pitch == -0.4f);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_LOOK);
    assert(!control.lookRelative);
    assert(control.lookYaw == 1.25f && control.lookPitch == -0.3f);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_LOOK);
    assert(control.lookRelative);
    assert(control.lookYaw == -0.5f && control.lookPitch == 0.1f);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_INPUT);
    assert(control.playerInput.forward == 1.0f);
    assert(control.playerInput.strafe == -0.5f);
    assert(control.playerInput.vertical == 1.0f);
    assert(control.playerInput.sprint);
    assert(control.playerInput.frames == 120u);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_MOUSE_LEFT);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_MOUSE_RIGHT);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_UI_CLICK);
    assert(control.uiX == 640.5f && control.uiY == 557.0f);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_UI_KEY);
    assert(strcmp(control.uiKey, "i") == 0);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_SHIP_BEGIN);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_SHIP_ENTER);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_SHIP_EXIT);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_SHIP_INPUT);
    assert(control.shipInput.forward == 0.75f);
    assert(control.shipInput.strafe == -0.25f);
    assert(control.shipInput.vertical == 1.0f);
    assert(control.shipInput.frames == 180u);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_SHIP_EXHAUST);
    assert(control.shipExhaustDemand == 0.65f);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_SHIP_DUST);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_SHIP_CRUISE);
    assert(control.shipCruise == 132.5f);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_SHIP_BRAKE);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_SHIP_LOADOUT);
    assert(control.shipLaden);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_SHIP_LOADOUT);
    assert(!control.shipLaden);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_SHIP_AUTOPILOT);
    assert(control.shipAutopilot);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_SHIP_AUTOPILOT);
    assert(!control.shipAutopilot);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_SHIP_LAND && control.shipLand);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_SHIP_LAND && !control.shipLand);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_VIEW);
    assert(control.thirdPerson);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_VIEW);
    assert(!control.thirdPerson);
    assert(DebugControlPoll(&control) ==
           DEBUG_CONTROL_COMMAND_RENDER_PICK);
    assert(control.renderPickX == 640 && control.renderPickY == 360);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_QUIT);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_NONE);

    assert(DebugControlReply(&control,
                             "DEBUG_CONTROL capture ok png=%s\n",
                             "screenshots/test.png"));
    close(outputPipe[1]);
    char response[256];
    ssize_t responseLength = read(outputPipe[0], response, sizeof(response) - 1);
    assert(responseLength > 0);
    response[responseLength] = '\0';
    assert(strcmp(response,
                  "DEBUG_CONTROL capture ok png=screenshots/test.png\n") == 0);

    close(inputPipe[0]);
    close(inputPipe[1]);
    close(outputPipe[0]);
}

static void TestBlockCommands(void)
{
    DebugControl control;
    DebugControlInit(&control, true);
    assert(DebugControlParseText(&control, "block inspect 136") ==
           DEBUG_CONTROL_COMMAND_BLOCK_INSPECT);
    assert(strcmp(control.blockQuery, "136") == 0);
    assert(DebugControlParseText(&control, "block inspect fire_ash") ==
           DEBUG_CONTROL_COMMAND_BLOCK_INSPECT);
    assert(strcmp(control.blockQuery, "fire_ash") == 0);
    assert(DebugControlParseText(&control, "block set -17 81 9 Coral Limestone") ==
           DEBUG_CONTROL_COMMAND_BLOCK_SET);
    assert(control.blockSetX == -17 && control.blockSetY == 81 &&
           control.blockSetZ == 9);
    assert(strcmp(control.blockQuery, "coral limestone") == 0);
    assert(DebugControlParseText(&control, "block gallery 1 -32 3") ==
           DEBUG_CONTROL_COMMAND_BLOCK_GALLERY);
    assert(control.blockGalleryX == 1 && control.blockGalleryY == -32 &&
           control.blockGalleryZ == 3);
    assert(DebugControlParseText(&control, "block inspect") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&control, "block set 1 2 3") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(
               &control, "block set 1000001 2 3 glass") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&control, "block gallery 1 2") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(
               &control, "block gallery 1000001 2 3") ==
           DEBUG_CONTROL_COMMAND_INVALID);
}

static void TestCellInspectAddressBounds(void)
{
    DebugControl control;
    DebugControlInit(&control, true);

    /* Valid addresses: face is a SurfaceFace ordinal (0-5), U/V are face-block
     * coordinates (0-262143) and RADIAL keeps the block-coordinate range. */
    assert(DebugControlParseText(
               &control, "cell inspect address 4 262143 1032 10") ==
           DEBUG_CONTROL_COMMAND_CELL_INSPECT);
    assert(control.cellInspectByAddress);
    assert(control.cellInspectFace == 4);
    assert(control.cellInspectX == 262143 && control.cellInspectZ == 1032 &&
           control.cellInspectY == 10);
    assert(DebugControlParseText(
               &control, "cell inspect address 0 0 0 -1000000") ==
           DEBUG_CONTROL_COMMAND_CELL_INSPECT);
    assert(control.cellInspectFace == 0 && control.cellInspectX == 0 &&
           control.cellInspectY == -1000000 && control.cellInspectZ == 0);

    /* Out-of-range addresses must not parse as CELL_INSPECT at all, and must
     * not overwrite the last accepted target. These three used to be written
     * unconditionally and rejected later by the surface contract, which made an
     * invalid DSL line look like a runtime failure instead of a parse failure. */
    control.cellInspectByAddress = false;
    control.cellInspectFace = -1;
    control.cellInspectX = -1;
    control.cellInspectY = -1;
    control.cellInspectZ = -1;
    const char *invalid[] = {
        "cell inspect address 99 5000 5000 3",
        "cell inspect address 0 262144 0 0",
        "cell inspect address 0 0 262144 0",
        "cell inspect address 6 0 0 0",
        "cell inspect address -1 0 0 0",
        "cell inspect address 0 -1 0 0",
        "cell inspect address 0 0 0 1000001",
        "cell inspect address 0 0 0 -1000001"
    };
    for (unsigned index = 0;
         index < sizeof(invalid) / sizeof(invalid[0]); index++) {
        DebugControlCommand command =
            DebugControlParseText(&control, invalid[index]);
        assert(command != DEBUG_CONTROL_COMMAND_CELL_INSPECT);
        assert(!control.cellInspectByAddress);
        assert(control.cellInspectFace == -1);
        assert(control.cellInspectX == -1 && control.cellInspectY == -1 &&
               control.cellInspectZ == -1);
    }

    /* A trailing token is not a valid address either. */
    assert(DebugControlParseText(
               &control, "cell inspect address 0 3 1032 10 extra") !=
           DEBUG_CONTROL_COMMAND_CELL_INSPECT);

    /* The non-address form keeps its own range check and clears the flag. */
    assert(DebugControlParseText(&control, "cell inspect 1 -2 3") ==
           DEBUG_CONTROL_COMMAND_CELL_INSPECT);
    assert(!control.cellInspectByAddress);
    assert(control.cellInspectX == 1 && control.cellInspectY == -2 &&
           control.cellInspectZ == 3);
    assert(DebugControlParseText(&control, "cell inspect 1000001 0 0") !=
           DEBUG_CONTROL_COMMAND_CELL_INSPECT);
}

static void TestSurfacePoseCommand(void)
{
    DebugControl control;
    DebugControlInit(&control, true);
    assert(DebugControlParseText(
               &control, "surface pose -0.9272913863 0.7297913598 9 0.25 -0.5") ==
           DEBUG_CONTROL_COMMAND_SURFACE_POSE);
    assert(control.surfacePoseLongitude == -0.9272913863);
    assert(control.surfacePoseLatitude == 0.7297913598);
    assert(control.surfacePoseRadial == 9.0);
    assert(control.surfacePoseYaw == 0.25);
    assert(control.surfacePosePitch == -0.5);
    assert(DebugControlParseText(&control, "surface pose 1 2 3 4") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&control, "surface pose 1 2 3 4 5 trailing") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(
               &control, "surface address 3 262143 2040 3.5 -1.25 -0.75") ==
           DEBUG_CONTROL_COMMAND_SURFACE_ADDRESS);
    assert(control.surfaceAddressFace == 3);
    assert(control.surfaceAddressU == 262143);
    assert(control.surfaceAddressV == 2040);
    assert(control.surfaceAddressAltitude == 3.5);
    assert(control.surfaceAddressYaw == -1.25);
    assert(control.surfaceAddressPitch == -0.75);
    assert(DebugControlParseText(&control,"surface monuments") ==
           DEBUG_CONTROL_COMMAND_SURFACE_MONUMENTS);
    assert(DebugControlParseText(&control,"surface monument ring 1 -550 2.5 -1300 0 4000 0") ==
           DEBUG_CONTROL_COMMAND_SURFACE_MONUMENT);
    assert(!strcmp(control.monumentKind,"ring") && control.monumentOrdinal==1);
    assert(control.monumentView[1]==2.5f && control.monumentView[4]==4000);
    assert(DebugControlParseText(&control,"surface monument ring 0 1 2 3 4 5") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&control,"surface monument ring 0 1 2 nan 4 5 6") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&control,"surface monument ring -1 1 2 3 4 5 6") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&control,"surface monument ring 0 1 2 3 4 5 6 x") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(
               &control, "surface address 1 2 3 4 5") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(
               &control, "surface address 1 2 3 4 5 6 trailing") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&control, "fly on") ==
           DEBUG_CONTROL_COMMAND_FLY);
    assert(control.flyEnabled);
    assert(DebugControlParseText(&control, "fly off") ==
           DEBUG_CONTROL_COMMAND_FLY);
    assert(!control.flyEnabled);
    assert(DebugControlParseText(&control, "fly yes") ==
           DEBUG_CONTROL_COMMAND_INVALID);
}

static void TestFloraCommands(void)
{
    DebugControl control;
    DebugControlInit(&control, true);
    assert(DebugControlParseText(&control, "flora inspect 12") ==
           DEBUG_CONTROL_COMMAND_FLORA_INSPECT);
    assert(strcmp(control.floraQuery, "12") == 0);
    assert(DebugControlParseText(&control, "flora inspect Quercus_robur") ==
           DEBUG_CONTROL_COMMAND_FLORA_INSPECT);
    assert(strcmp(control.floraQuery, "quercus_robur") == 0);
    assert(DebugControlParseText(&control, "flora sample -44 91") ==
           DEBUG_CONTROL_COMMAND_FLORA_SAMPLE);
    assert(control.floraSampleX == -44 && control.floraSampleZ == 91);
    assert(DebugControlParseText(&control, "flora gallery 1 -32 3") ==
           DEBUG_CONTROL_COMMAND_FLORA_GALLERY);
    assert(control.floraGalleryX == 1 && control.floraGalleryY == -32 &&
           control.floraGalleryZ == 3);
    assert(DebugControlParseText(&control, "flora near") ==
           DEBUG_CONTROL_COMMAND_FLORA_NEAR);
    assert(control.floraNearbyRadius ==
           DEBUG_CONTROL_FLORA_NEAR_DEFAULT_RADIUS);
    assert(DebugControlParseText(&control, "flora near 48") ==
           DEBUG_CONTROL_COMMAND_FLORA_NEAR);
    assert(control.floraNearbyRadius == 48u);
    assert(DebugControlParseText(&control, "flora inspect") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&control, "flora sample 1") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&control, "flora sample 1000001 0") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&control, "flora gallery 1 2") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    const char *invalidNear[] = {
        "flora near 0", "flora near 257", "flora near 12x",
        "flora near 12 extra", "flora nearby 12"
    };
    for (unsigned i = 0; i < sizeof(invalidNear) / sizeof(invalidNear[0]); i++)
        assert(DebugControlParseText(&control, invalidNear[i]) ==
               DEBUG_CONTROL_COMMAND_INVALID);
}

static void TestTerrainMapCommands(void)
{
    DebugControl control;
    DebugControlInit(&control, true);
    assert(!control.terrainHistoryDisabled);
    assert(DebugControlParseText(&control, "terrain history off") ==
           DEBUG_CONTROL_COMMAND_TERRAIN_HISTORY);
    assert(control.terrainHistoryDisabled);
    assert(DebugControlParseText(&control, "terrain history on") ==
           DEBUG_CONTROL_COMMAND_TERRAIN_HISTORY);
    assert(!control.terrainHistoryDisabled);
    assert(DebugControlParseText(&control, "terrain history off extra") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(!control.newWorldSeedSelected);
    assert(DebugControlParseText(&control, "world seed 1235") ==
           DEBUG_CONTROL_COMMAND_WORLD_SEED);
    assert(control.newWorldSeedSelected);
    assert(control.newWorldSeed == 1235u);
    assert(DebugControlParseText(&control, "world seed 0") ==
           DEBUG_CONTROL_COMMAND_WORLD_SEED);
    assert(control.newWorldSeedSelected);
    assert(control.newWorldSeed == 0u);
    assert(DebugControlParseText(&control, "world seed auto") ==
           DEBUG_CONTROL_COMMAND_WORLD_SEED);
    assert(!control.newWorldSeedSelected);
    const char *invalidWorldSeed[] = {
        "world seed", "world seed -1", "world seed 12x",
        "world seed 1235 extra", "world seedx"
    };
    for (size_t i = 0; i < sizeof(invalidWorldSeed) / sizeof(invalidWorldSeed[0]); i++) {
        assert(DebugControlParseText(&control, invalidWorldSeed[i]) ==
               DEBUG_CONTROL_COMMAND_INVALID);
    }
    assert(DebugControlParseText(&control, "hud visible off") ==
           DEBUG_CONTROL_COMMAND_HUD_HIDE);
    assert(DebugControlParseText(&control, "hud visible on") ==
           DEBUG_CONTROL_COMMAND_HUD_SHOW);
    assert(DebugControlParseText(&control, "hud visible off extra") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&control, "hud debug on") ==
           DEBUG_CONTROL_COMMAND_HUD_DEBUG_ON);
    assert(DebugControlParseText(&control, "hud debug off") ==
           DEBUG_CONTROL_COMMAND_HUD_DEBUG_OFF);
    assert(DebugControlParseText(&control, "map zoom 1") == DEBUG_CONTROL_COMMAND_MAP_ZOOM);
    assert(control.mapZoom == 0);
    assert(DebugControlParseText(&control, "map zoom 10") == DEBUG_CONTROL_COMMAND_MAP_ZOOM);
    assert(control.mapZoom == 9);
    assert(DebugControlParseText(&control, "map zoom 11") == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&control, "map zoom 0") == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&control, "map zoom 2 x") == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&control, "map zoom1") == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&control, "map layer liquids on") ==
           DEBUG_CONTROL_COMMAND_MAP_LAYER_LIQUIDS);
    assert(control.mapLiquidsVisible);
    assert(DebugControlParseText(&control, "map layer liquids off") ==
           DEBUG_CONTROL_COMMAND_MAP_LAYER_LIQUIDS);
    assert(!control.mapLiquidsVisible);
    assert(DebugControlParseText(&control, "surface debug home") ==
           DEBUG_CONTROL_COMMAND_SURFACE_DEBUG_HOME);

    assert(DebugControlParseText(&control, "surface debug cube") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    const char *styles[] = { "temperate", "desert", "ice", "lava", "crater" };
    for (int style = 0; style < 5; style++) {
        char command[80];
        snprintf(command, sizeof(command), "surface debug planet %s %u",
                 styles[style], 100u + (unsigned)style);
        assert(DebugControlParseText(&control, command) ==
               DEBUG_CONTROL_COMMAND_SURFACE_DEBUG_PLANET);
        assert(control.surfaceDebugStyle == (DebugControlSurfaceStyle)style);
        assert(control.surfaceDebugSeed == 100u + (unsigned)style);
    }
    assert(DebugControlParseText(
               &control, "surface debug planet gas 1") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(
               &control, "surface debug planet lava") ==
           DEBUG_CONTROL_COMMAND_INVALID);
}

static void TestEvolutionPreviewCommand(void)
{
    DebugControl control;
    DebugControlInit(&control, true);
    assert(DebugControlParseText(&control,
           "evolution preview flight 123 110 90 130 1") ==
           DEBUG_CONTROL_COMMAND_EVOLUTION_PREVIEW);
    assert(control.previewType == 1);
    assert(control.previewSeed == 123u);
    assert(control.previewLength == 110);
    assert(control.previewWidth == 90);
    assert(control.previewAppendages == 130);
    assert(control.previewSilhouette == 1);
    assert(DebugControlParseText(&control,
           "evolution preview ground 123 49 100 100 0") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&control,
           "evolution preview unknown 123 100 100 100 0") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    const char *actions[] = {"idle", "wander", "seek_habitat", "forage", "seek_food",
        "drink", "seek_water", "rest", "seek_shelter", "flee", "hunt", "scavenge",
        "mate", "nest", "alert", "dead"};
    for (int i = 0; i < 16; i++) {
        char command[100];
        snprintf(command, sizeof(command), "evolution pose %s 1.5 0.25 -0.5", actions[i]);
        assert(DebugControlParseText(&control, command) == DEBUG_CONTROL_COMMAND_EVOLUTION_POSE);
        assert(control.previewAction == i && control.previewSpeed == 1.5f);
        assert(control.previewPhase == 0.25f && control.previewTurn == -0.5f);
    }
    const char *invalid[] = {"evolution pose unknown 0 0 0", "evolution pose rest -1 0 0",
        "evolution pose rest 0 nan 0", "evolution pose rest 0 1 0",
        "evolution pose rest 0 0 2", "evolution pose rest 0 0 0 trailing",
        "evolution pose rest 0 0", "evolution pose live trailing"};
    for (unsigned i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        assert(DebugControlParseText(&control, invalid[i]) == DEBUG_CONTROL_COMMAND_INVALID);
    }
    assert(DebugControlParseText(&control, "evolution pose live") ==
           DEBUG_CONTROL_COMMAND_EVOLUTION_POSE && control.previewAction == -1);
    assert(DebugControlParseText(&control, "evolution pose freeze") ==
           DEBUG_CONTROL_COMMAND_EVOLUTION_POSE && control.previewAction == -2);
    assert(DebugControlParseText(&control,
        "evolution scenario 0.1 1 0 0.5 1 0 1 0 2") ==
        DEBUG_CONTROL_COMMAND_EVOLUTION_SCENARIO);
    assert(control.scenarioValues[0] == 0.1f && control.scenarioValues[3] == 0.5f);
    assert(control.scenarioValues[4] == 1 && control.scenarioValues[5] == 0);
    assert(control.scenarioDanger == 2);
    const char *invalidScenarios[] = {
        "evolution scenario -0.1 1 0 0 1 1 1 0 0",
        "evolution scenario 1 1 0 0 1.1 1 1 0 0",
        "evolution scenario 1 1 nan 0 1 1 1 0 0",
        "evolution scenario 1 1 0 inf 1 1 1 0 0",
        "evolution scenario 1 1 0 0 1 1 1 0 3",
        "evolution scenario 1 1 0 0 1 1 1 0 -1",
        "evolution scenario 1 1 0 0 1 1 1 0 1.5",
        "evolution scenario 1 1 0 0 1 1 1 0",
        "evolution scenario 1 1 0 0 1 1 1 0 0 extra",
        "evolution pose freeze extra"
    };
    for (unsigned i = 0; i < sizeof(invalidScenarios) / sizeof(invalidScenarios[0]); i++) {
        assert(DebugControlParseText(&control, invalidScenarios[i]) == DEBUG_CONTROL_COMMAND_INVALID);
        assert(control.scenarioValues[0] == 0.1f && control.scenarioDanger == 2);
    }
}

static void TestEvolutionCommands(void)
{
    int inputPipe[2];
    assert(pipe(inputPipe) == 0);
    DebugControl control;
    DebugControlInitFds(&control, true, inputPipe[0], STDOUT_FILENO);
    const char *commands =
        "evolution inspect\n"
        "evolution inspect 64\n"
        "evolution focus\n"
        "evolution focus 48\n"
        "evolution region\n"
        "evolution advance 96\n"
        "evolution bootstrap status\n"
        "evolution atlas\n"
        "evolution catalog\n";
    assert(write(inputPipe[1], commands, strlen(commands)) ==
           (ssize_t)strlen(commands));
    assert(DebugControlPoll(&control) ==
           DEBUG_CONTROL_COMMAND_EVOLUTION_INSPECT);
    assert(control.evolutionRadius == 24.0f);
    assert(DebugControlPoll(&control) ==
           DEBUG_CONTROL_COMMAND_EVOLUTION_INSPECT);
    assert(control.evolutionRadius == 64.0f);
    assert(DebugControlPoll(&control) ==
           DEBUG_CONTROL_COMMAND_EVOLUTION_FOCUS);
    assert(control.evolutionRadius == 24.0f);
    assert(DebugControlPoll(&control) ==
           DEBUG_CONTROL_COMMAND_EVOLUTION_FOCUS);
    assert(control.evolutionRadius == 48.0f);
    assert(DebugControlPoll(&control) ==
           DEBUG_CONTROL_COMMAND_EVOLUTION_REGION);
    assert(DebugControlPoll(&control) ==
           DEBUG_CONTROL_COMMAND_EVOLUTION_ADVANCE);
    assert(control.evolutionAdvanceDays == 96.0f);
    assert(DebugControlPoll(&control) ==
           DEBUG_CONTROL_COMMAND_EVOLUTION_BOOTSTRAP);
    assert(DebugControlPoll(&control) ==
           DEBUG_CONTROL_COMMAND_EVOLUTION_ATLAS);
    assert(DebugControlPoll(&control) ==
           DEBUG_CONTROL_COMMAND_EVOLUTION_CATALOG);
    close(inputPipe[0]);
    close(inputPipe[1]);
}

static void TestWeatherCommands(void)
{
    DebugControl control;
    DebugControlInit(&control, true);
    assert(DebugControlParseText(&control, "weather inspect") ==
           DEBUG_CONTROL_COMMAND_WEATHER_INSPECT);
    assert(DebugControlParseText(
               &control, "weather force freezing-rain 0.75 240") ==
           DEBUG_CONTROL_COMMAND_WEATHER_FORCE);
    assert(strcmp(control.weatherPhenomenon, "freezing-rain") == 0);
    assert(control.weatherIntensity == 0.75f);
    assert(control.weatherFrames == 240u);
    assert(DebugControlParseText(
               &control, "weather cloud cumulonimbus 0.85 360") ==
           DEBUG_CONTROL_COMMAND_WEATHER_CLOUD_FORCE);
    assert(strcmp(control.weatherCloudGenus, "cumulonimbus") == 0);
    assert(control.weatherCloudCoverage == 0.85f);
    assert(control.weatherCloudFrames == 360u);
    assert(DebugControlParseText(
               &control, "weather tornado force 0.9 720 64") ==
           DEBUG_CONTROL_COMMAND_WEATHER_TORNADO_FORCE);
    assert(control.weatherTornadoIntensity == 0.9f);
    assert(control.weatherTornadoFrames == 720u);
    assert(control.weatherTornadoDistance == 64.0f);
    assert(DebugControlParseText(
               &control, "weather tornado force 0.7 360") ==
           DEBUG_CONTROL_COMMAND_WEATHER_TORNADO_FORCE);
    assert(control.weatherTornadoDistance == 48.0f);
    assert(DebugControlParseText(&control, "weather tornado clear") ==
           DEBUG_CONTROL_COMMAND_WEATHER_TORNADO_CLEAR);
    assert(DebugControlParseText(
               &control, "weather fire ignite -12 73 44 0.85") ==
           DEBUG_CONTROL_COMMAND_WEATHER_FIRE_IGNITE);
    assert(control.weatherFireX == -12 && control.weatherFireY == 73 &&
           control.weatherFireZ == 44);
    assert(control.weatherFireIntensity == 0.85f);
    assert(DebugControlParseText(
               &control, "weather fire suppress -12 73 44 9.5 0.6") ==
           DEBUG_CONTROL_COMMAND_WEATHER_FIRE_SUPPRESS);
    assert(control.weatherFireRadius == 9.5f);
    assert(control.weatherFireSuppression == 0.6f);
    assert(DebugControlParseText(
               &control, "weather fire suppress -12 73 44 0") ==
           DEBUG_CONTROL_COMMAND_WEATHER_FIRE_SUPPRESS);
    assert(control.weatherFireRadius == 0.0f);
    assert(control.weatherFireSuppression == 1.0f);
    assert(DebugControlParseText(&control, "weather fire clear") ==
           DEBUG_CONTROL_COMMAND_WEATHER_FIRE_CLEAR);
    assert(DebugControlParseText(&control, "weather cloud clear") ==
           DEBUG_CONTROL_COMMAND_WEATHER_CLOUD_CLEAR);
    assert(DebugControlParseText(&control, "weather clear") ==
           DEBUG_CONTROL_COMMAND_WEATHER_CLEAR);
    assert(DebugControlParseText(&control, "weather damage off") ==
           DEBUG_CONTROL_COMMAND_WEATHER_DAMAGE);
    assert(!control.weatherDamageEnabled);
    assert(DebugControlParseText(&control, "weather damage on") ==
           DEBUG_CONTROL_COMMAND_WEATHER_DAMAGE);
    assert(control.weatherDamageEnabled);
    assert(DebugControlParseText(&control, "weather step 25") ==
           DEBUG_CONTROL_COMMAND_WEATHER_STEP);
    assert(control.weatherTicks == 25u);

    assert(DebugControlParseText(
               &control, "weather force hail -0.1 10") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(
               &control, "weather force hail 1.1 10") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(
               &control, "weather force hail 0.5 0") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(
               &control, "weather cloud cirrus -0.1 10") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(
               &control, "weather cloud cirrus 1.1 10") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(
               &control, "weather cloud cirrus 0.5 0") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(
               &control, "weather tornado force 1.1 10") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(
               &control, "weather tornado force 0.5 0") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(
               &control, "weather tornado force 0.5 10 7") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(
               &control, "weather fire ignite 0 70 0 0") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(
               &control, "weather fire ignite 1000001 70 0 0.5") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(
               &control, "weather fire suppress 0 70 0 65") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(
               &control, "weather fire suppress 0 70 0 4 1.1") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&control, "weather tornado force 0.5 10 far") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&control, "weather fire suppress 0 70 0 4 hard") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&control, "weather step 0") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&control, "weather damage maybe") ==
           DEBUG_CONTROL_COMMAND_INVALID);
}

static void TestMarkerCommandsPreserveUtf8Names(void)
{
    int inputPipe[2];
    assert(pipe(inputPipe) == 0);
    DebugControl control;
    DebugControlInitFds(&control, true, inputPipe[0], STDOUT_FILENO);
    const char *commands =
        "MARKER ADD 12.5 -8 Cyan Base \xe8\x83\xa1\xe9\x9b\xaa\xe5\xb2\xa9\n"
        "marker list\n"
        "marker target 42\n"
        "marker target none\n"
        "marker remove 42\n";
    assert(write(inputPipe[1], commands, strlen(commands)) ==
           (ssize_t)strlen(commands));
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_MARKER_ADD);
    assert(control.marker.x == 12.5f && control.marker.z == -8.0f);
    assert(strcmp(control.marker.color, "cyan") == 0);
    assert(strcmp(control.marker.name,
                  "Base \xe8\x83\xa1\xe9\x9b\xaa\xe5\xb2\xa9") == 0);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_MARKER_LIST);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_MARKER_TARGET);
    assert(control.marker.id == 42u);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_MARKER_TARGET);
    assert(control.marker.id == 0u);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_MARKER_REMOVE);
    assert(control.marker.id == 42u);
    close(inputPipe[0]);
    close(inputPipe[1]);
}

static void TestInvalidParameterizedCommands(void)
{
    int inputPipe[2];
    assert(pipe(inputPipe) == 0);
    DebugControl control;
    DebugControlInitFds(&control, true, inputPipe[0], STDOUT_FILENO);
    const char *commands =
        "teleport nan 2 3 0 0\n"
        "teleport 1 2 3 0 2\n"
        "input 2 0 0 0 1\n"
        "input 0 0 0 0 601\n"
        "ship input 0 0 2 1\n"
        "ship autopilot\nship autopilot on extra\n"
        "ship land\nship land off extra\n"
        "ship loadout\nship loadout carrier\nship loadout laden extra\n"
        "ship input 0 0 0 0\n"
        "ship exhaust 1.1\nship cruise nan\nship cruise 3201\nship cruise 1 xx\n"
        "fluid set 0 1 0 256\n"
        "fluid step 0\n"
        "stream wait 0\n"
        "stream wait 3601\n"
        "stream wait 12 trailing\n"
        "marker add 1 2 red\n"
        "marker target 0\n";
    assert(write(inputPipe[1], commands, strlen(commands)) ==
           (ssize_t)strlen(commands));
    for (int index = 0; index < 24; index++) {
        assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_INVALID);
    }
    close(inputPipe[0]);
    close(inputPipe[1]);
}

static void TestFinalCommandWithoutNewline(void)
{
    int inputPipe[2];
    assert(pipe(inputPipe) == 0);
    DebugControl control;
    DebugControlInitFds(&control, true, inputPipe[0], STDOUT_FILENO);
    assert(write(inputPipe[1], "quit", 4) == 4);
    close(inputPipe[1]);

    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_NONE);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_QUIT);
    assert(DebugControlPoll(&control) == DEBUG_CONTROL_COMMAND_NONE);
    close(inputPipe[0]);
}

static void TestAwaitLine(void)
{
    int input[2], output[2];
    assert(pipe(input) == 0 && pipe(output) == 0);
    DebugControl control;
    DebugControlInitFds(&control, true, input[0], output[1]);
    char line[64];
    // The second call must consume the read-ahead, even with the writer
    // open and no more bytes in the kernel pipe.
    const char batch[] = "status\nwait frames 2\nex";
    assert(write(input[1], batch, sizeof(batch)-1) == (ssize_t)sizeof(batch)-1);
    assert(DebugControlAwaitLine(&control, line, sizeof(line)) == DEBUG_CONTROL_READ_LINE);
    assert(strcmp(line, "status") == 0);
    assert(DebugControlAwaitLine(&control, line, sizeof(line)) == DEBUG_CONTROL_READ_LINE);
    assert(strcmp(line, "wait frames 2") == 0);
    assert(DebugControlReadLine(&control, line, sizeof(line)) == DEBUG_CONTROL_READ_NONE);
    assert(write(input[1], "it 6", 4) == 4);
    close(input[1]);
    assert(DebugControlAwaitLine(&control, line, sizeof(line)) == DEBUG_CONTROL_READ_LINE);
    assert(strcmp(line, "exit 6") == 0);
    assert(DebugControlAwaitLine(&control, line, sizeof(line)) == DEBUG_CONTROL_READ_EOF);
    close(input[0]);

    // A client can stop listening before it closes the input pipe.
    assert(pipe(input) == 0);
    DebugControlInitFds(&control, true, input[0], output[1]);
    close(output[0]);
    assert(DebugControlAwaitLine(&control, line, sizeof(line)) == DEBUG_CONTROL_READ_ERROR);
    assert(DebugControlAwaitLine(&control, line, sizeof(line)) == DEBUG_CONTROL_READ_EOF);
    close(input[0]);
    close(input[1]);
    close(output[1]);
}

/* The ready line advertises command groups. Every advertised probe must parse
 * to a real command, every advertised name must appear in the joined list, and
 * `quit` must stay out of it because the DSL rejects it in favour of `exit`. */
static void TestCommandGroups(void)
{
    DebugControl control = { 0 };
    DebugControlInitFds(&control, true, -1, -1);

    size_t count = DebugControlCommandGroupCount();
    assert(count > 0u);

    const char *joined = DebugControlCommandGroups();
    assert(joined && joined[0] != '\0');
    assert(strstr(joined, "quit") == NULL);
    assert(strstr(joined, ",photo,") != NULL);

    for (size_t index = 0; index < count; index++) {
        const char *name = DebugControlCommandGroupName(index);
        const char *probe = DebugControlCommandGroupProbe(index);
        assert(name && name[0] != '\0');
        assert(probe && probe[0] != '\0');
        assert(strstr(joined, name) != NULL);

        DebugControlCommand command = DebugControlParseText(&control, probe);
        assert(command != DEBUG_CONTROL_COMMAND_NONE);
        assert(command != DEBUG_CONTROL_COMMAND_INVALID);
        assert(command != DEBUG_CONTROL_COMMAND_QUIT);
    }
    assert(DebugControlCommandGroupName(count) == NULL);
    assert(DebugControlCommandGroupProbe(count) == NULL);
}

static void TestPhotoCommands(void)
{
    DebugControl control = {0};
    assert(DebugControlParseText(&control, "PHOTO ON") == DEBUG_CONTROL_COMMAND_PHOTO);
    assert(control.photoAction == DEBUG_PHOTO_ON);
    assert(DebugControlParseText(&control, "photo move -5.5 30 1200.5") ==
           DEBUG_CONTROL_COMMAND_PHOTO);
    assert(control.photoAction == DEBUG_PHOTO_MOVE && control.photoArgs[0] == -5.5 &&
           control.photoArgs[1] == 30 && control.photoArgs[2] == 1200.5);
    assert(DebugControlParseText(&control, "photo look -1.3 .125") == DEBUG_CONTROL_COMMAND_PHOTO);
    assert(control.photoAction == DEBUG_PHOTO_LOOK && control.photoArgs[1] == .125);
    assert(DebugControlParseText(&control, "photo fov 20") == DEBUG_CONTROL_COMMAND_PHOTO);
    assert(control.photoAction == DEBUG_PHOTO_FOV && control.photoArgs[0] == 20);
    assert(DebugControlParseText(&control, "photo speed .25") == DEBUG_CONTROL_COMMAND_PHOTO);
    assert(control.photoAction == DEBUG_PHOTO_SPEED && control.photoArgs[0] == .25);
    assert(DebugControlParseText(&control, "photo reset") == DEBUG_CONTROL_COMMAND_PHOTO);
    assert(control.photoAction == DEBUG_PHOTO_RESET);
    assert(DebugControlParseText(&control, "photo neutral") == DEBUG_CONTROL_COMMAND_PHOTO);
    assert(control.photoAction == DEBUG_PHOTO_NEUTRAL);
    assert(DebugControlParseText(&control, "photo light 0") == DEBUG_CONTROL_COMMAND_PHOTO);
    assert(control.photoAction == DEBUG_PHOTO_LIGHT && control.photoArgs[0] == 0);
    assert(DebugControlParseText(&control, "photo fog 2") == DEBUG_CONTROL_COMMAND_PHOTO);
    assert(control.photoAction == DEBUG_PHOTO_FOG && control.photoArgs[0] == 2);
    assert(DebugControlParseText(&control, "photo exposure -1") == DEBUG_CONTROL_COMMAND_PHOTO);
    assert(control.photoAction == DEBUG_PHOTO_EXPOSURE && control.photoArgs[0] == -1);
    assert(DebugControlParseText(&control, "photo off") == DEBUG_CONTROL_COMMAND_PHOTO);
    assert(control.photoAction == DEBUG_PHOTO_OFF);
    const char *invalid[] = {"photo", "photo fov 4", "photo speed inf", "photo fov 75 extra",
        "photo move 1 0", "photo move 0 0 nan", "photo look 0 2", "photo look inf 0",
        "photo speed 0.1", "photo off extra", "photo reset 0", "photo move0 0 0",
        "photo light 2.001", "photo light -1", "photo fog -0.1", "photo fog nan",
        "photo fog 2.1", "photo exposure inf", "photo exposure 1.01", "photo exposure -1.01",
        "photo exposure 1 extra", "photo neutral 1"};
    for (unsigned i = 0; i < sizeof invalid / sizeof *invalid; i++)
        assert(DebugControlParseText(&control, invalid[i]) == DEBUG_CONTROL_COMMAND_INVALID);
}

int main(void)
{
    TestPhotoCommands();
    DebugControl geology = { 0 };
    assert(DebugControlParseText(&geology, "input manual") == DEBUG_CONTROL_COMMAND_INPUT_MODE);
    assert(geology.manualInput);
    assert(DebugControlParseText(&geology, "input scripted") == DEBUG_CONTROL_COMMAND_INPUT_MODE);
    assert(!geology.manualInput);
    assert(DebugControlParseText(&geology, "input manual extra") == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "ui click 640 557") ==
           DEBUG_CONTROL_COMMAND_UI_CLICK);
    assert(geology.uiX == 640.0f && geology.uiY == 557.0f);
    assert(DebugControlParseText(&geology, "ui wheel 121.5 7 -0.25") ==
           DEBUG_CONTROL_COMMAND_UI_WHEEL);
    assert(geology.uiX == 121.5f && geology.uiY == 7 && geology.uiWheel == -0.25f);
    assert(DebugControlParseText(&geology, "UI KEY I") ==
           DEBUG_CONTROL_COMMAND_UI_KEY);
    assert(strcmp(geology.uiKey, "i") == 0);
    assert(DebugControlParseText(&geology, "ui key never") ==
           DEBUG_CONTROL_COMMAND_UI_KEY);
    assert(strcmp(geology.uiKey, "never") == 0);
    const char *invalidUi[] = { "ui click", "ui click 1",
        "ui click -1 2", "ui click 1 -2", "ui click nan 2",
        "ui click inf 2", "ui click 1 2 extra", "ui wheel 1 2",
        "ui wheel 1 2 0", "ui wheel 1 2 nan", "ui wheel -1 2 1",
        "ui wheel 1 inf 1", "ui wheel 1 2 1 extra", "ui move 1 2",
        "ui key", "ui key i extra", "ui key i j" };
    for (unsigned i = 0; i < sizeof(invalidUi) / sizeof(invalidUi[0]); i++)
        assert(DebugControlParseText(&geology, invalidUi[i]) ==
               DEBUG_CONTROL_COMMAND_INVALID);

    assert(DebugControlParseText(&geology, "view distance 12") == DEBUG_CONTROL_COMMAND_VIEW_DISTANCE);
    assert(geology.viewDistance == 12);
    assert(DebugControlParseText(&geology, "view distance 1") == DEBUG_CONTROL_COMMAND_VIEW_DISTANCE);
    assert(geology.viewDistance == 1);
    const char *invalidDistance[] = { "view distance 0", "view distance 13", "view distance -1",
        "view distance 1.5", "view distance nan", "view distance 12 extra", "view distance" };
    for (unsigned i = 0; i < sizeof(invalidDistance)/sizeof(invalidDistance[0]); i++)
        assert(DebugControlParseText(&geology, invalidDistance[i]) == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "render pick 640 360") ==
           DEBUG_CONTROL_COMMAND_RENDER_PICK);
    assert(geology.renderPickX == 640 && geology.renderPickY == 360);
    assert(DebugControlParseText(&geology, "render shader export") ==
           DEBUG_CONTROL_COMMAND_RENDER_SHADER && geology.shaderAction == DEBUG_SHADER_EXPORT);
    assert(DebugControlParseText(&geology, "render shader reload") ==
           DEBUG_CONTROL_COMMAND_RENDER_SHADER && geology.shaderAction == DEBUG_SHADER_RELOAD);
    assert(DebugControlParseText(&geology, "render shader builtin") ==
           DEBUG_CONTROL_COMMAND_RENDER_SHADER && geology.shaderAction == DEBUG_SHADER_BUILTIN);
    const char *invalidShader[] = {
        "render shader", "render shader preview", "render shader reload other.frag",
        "render shader export ../", "render shader builtin extra", "render shaderx reload"
    };
    for (unsigned i = 0; i < sizeof(invalidShader) / sizeof(invalidShader[0]); i++)
        assert(DebugControlParseText(&geology, invalidShader[i]) == DEBUG_CONTROL_COMMAND_INVALID);
    const char *invalidPick[] = {
        "render pick", "render pick 1", "render pick -1 2",
        "render pick 1 -2", "render pick 16385 2",
        "render pick 1 2 extra", "render peek 1 2"
    };
    for (unsigned i = 0; i < sizeof(invalidPick) / sizeof(invalidPick[0]); i++)
        assert(DebugControlParseText(&geology, invalidPick[i]) ==
               DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "render far 32768 3") == DEBUG_CONTROL_COMMAND_RENDER_FAR);
    assert(geology.farDistance == 32768 && geology.farDetail == 3);
    assert(DebugControlParseText(&geology, "render far 16 1") == DEBUG_CONTROL_COMMAND_RENDER_FAR);
    assert(DebugControlParseText(&geology, "render far 15 1") == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "render far 32769 2") == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "render far 160 4") == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "render far 160 2 extra") == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "render lod delay 120") ==
           DEBUG_CONTROL_COMMAND_RENDER_LOD_DELAY && geology.lodDelayFrames == 120);
    assert(DebugControlParseText(&geology, "render lod delay 0") ==
           DEBUG_CONTROL_COMMAND_RENDER_LOD_DELAY && geology.lodDelayFrames == 0);
    assert(DebugControlParseText(&geology, "render lod delay -1") == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "render lod delay 36001") == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "render lod delay 3 extra") == DEBUG_CONTROL_COMMAND_INVALID);
    const struct {
        const char *command;
        RenderDebugMode mode;
    } validDebugModes[] = {
        { "render debug final", RENDER_DEBUG_MODE_FINAL },
        { "render debug off", RENDER_DEBUG_MODE_FINAL },
        { "render debug albedo", RENDER_DEBUG_MODE_ALBEDO },
        { "render debug normal", RENDER_DEBUG_MODE_NORMAL },
        { "render debug ao", RENDER_DEBUG_MODE_AO },
        { "render debug diffuse", RENDER_DEBUG_MODE_DIFFUSE },
        { "render debug specular", RENDER_DEBUG_MODE_SPECULAR },
        { "render debug lod-reference", RENDER_DEBUG_MODE_LOD_REFERENCE },
        { "render debug lod-depth", RENDER_DEBUG_MODE_LOD_DEPTH },
        { "render debug lod-material", RENDER_DEBUG_MODE_LOD_MATERIAL },
        { "render debug lod-root", RENDER_DEBUG_MODE_LOD_ROOT },
        { "render debug lod-owner", RENDER_DEBUG_MODE_LOD_OWNER },
        { "render debug lod-2", RENDER_DEBUG_MODE_LOD_2 },
        { "render debug lod-4", RENDER_DEBUG_MODE_LOD_4 },
        { "render debug lod-8", RENDER_DEBUG_MODE_LOD_8 },
        { "render debug lod-adaptive", RENDER_DEBUG_MODE_LOD_ADAPTIVE },
        { "render debug lod-adaptive-depth", RENDER_DEBUG_MODE_LOD_ADAPTIVE_DEPTH },
        { "render debug lod-adaptive-material", RENDER_DEBUG_MODE_LOD_ADAPTIVE_MATERIAL },
        { "render debug lod-adaptive-root", RENDER_DEBUG_MODE_LOD_ADAPTIVE_ROOT },
        { "render debug lod-adaptive-owner", RENDER_DEBUG_MODE_LOD_ADAPTIVE_OWNER },
        { "render debug lod-level", RENDER_DEBUG_MODE_LOD_LEVEL },
        { "render debug shadow", RENDER_DEBUG_MODE_SHADOW },
        { "render debug clay", RENDER_DEBUG_MODE_CLAY }
    };
    for (unsigned i = 0; i < sizeof(validDebugModes) / sizeof(validDebugModes[0]); i++) {
        assert(DebugControlParseText(&geology, validDebugModes[i].command) ==
               DEBUG_CONTROL_COMMAND_RENDER_DEBUG);
        assert(geology.renderDebugMode == validDebugModes[i].mode);
        assert(strcmp(RenderDebugModeName(geology.renderDebugMode),
                      RenderDebugModeName(validDebugModes[i].mode)) == 0);
    }
    assert(DebugControlParseText(&geology, "RENDER DEBUG NORMAL") ==
           DEBUG_CONTROL_COMMAND_RENDER_DEBUG);
    assert(geology.renderDebugMode == RENDER_DEBUG_MODE_NORMAL);
    assert(DebugControlParseText(&geology, "render subvoxel on") == DEBUG_CONTROL_COMMAND_RENDER_SUBVOXEL);
    assert(geology.subvoxelGallery);
    assert(DebugControlParseText(&geology, "render subvoxel carve 27 0 -2 43 8 2") == DEBUG_CONTROL_COMMAND_RENDER_SUBVOXEL);
    assert(geology.subvoxelCarve && geology.subvoxelBox[2] == -2);
    assert(DebugControlParseText(&geology, "render subvoxel carve 27 0 -2 43 0 2") == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "render subvoxel carve 27 0 -2 43 8 2 x") == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "render subvoxel off") == DEBUG_CONTROL_COMMAND_RENDER_SUBVOXEL);
    assert(!geology.subvoxelGallery && !geology.subvoxelCarve);
    assert(DebugControlParseText(&geology, "render subvoxel on extra") == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "render subvoxel") == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "render rock dda32 steps 1 2 -3 2.5 27") ==
           DEBUG_CONTROL_COMMAND_RENDER_ROCK);
    assert(geology.rock.traverse && geology.rock.resolution == 32 &&
           geology.rock.view == MICRO_STEPS && geology.rock.count == 27 &&
           geology.rock.z == -3 && geology.rock.size == 2.5f);
    assert(DebugControlParseText(&geology, "render rock mesh16 timed 0 0 0 1 9") ==
           DEBUG_CONTROL_COMMAND_RENDER_ROCK);
    assert(!geology.rock.traverse && geology.rock.timed && geology.rock.resolution == 16);
    assert(DebugControlParseText(&geology, "render rock lod final 1 2 3 3 1") ==
           DEBUG_CONTROL_COMMAND_RENDER_ROCK);
    assert(geology.rock.lod && !geology.rock.traverse && geology.rock.resolution == 32);
    assert(DebugControlParseText(&geology, "render rock off") == DEBUG_CONTROL_COMMAND_RENDER_ROCK);
    assert(geology.rock.count == 0);
    const char *invalidRocks[] = {
        "render rock off extra", "render rock dda64 final 1 2 3 4 1",
        "render rock lod steps 1 2 3 4 1",
        "render rock v8 steps 0 0 0 1 1", "render rock mesh32 final nan 2 3 4 1",
        "render rock dda16 timed 0 0 0 0 1", "render rock v8 final 0 0 0 1 28",
        "render rock v8 normal 1 1 1 1 1 extra"
    };
    for (size_t i = 0; i < sizeof(invalidRocks)/sizeof(invalidRocks[0]); i++)
        assert(DebugControlParseText(&geology, invalidRocks[i]) == DEBUG_CONTROL_COMMAND_INVALID);
    const char *invalidDebugModes[] = {
        "render debug", "render debug unknown", "render debug final extra",
        "render debugger", "render debug normal 1"
    };
    for (unsigned i = 0;
         i < sizeof(invalidDebugModes) / sizeof(invalidDebugModes[0]); i++)
        assert(DebugControlParseText(&geology, invalidDebugModes[i]) ==
               DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "world time 0.5") == DEBUG_CONTROL_COMMAND_WORLD_TIME);
    assert(geology.worldTime == 0.5f);
    assert(DebugControlParseText(&geology, "world time 0") == DEBUG_CONTROL_COMMAND_WORLD_TIME);
    assert(geology.worldTime == 0.0f);
    assert(DebugControlParseText(&geology, "world time 1") == DEBUG_CONTROL_COMMAND_WORLD_TIME);
    assert(geology.worldTime == 1.0f);
    assert(DebugControlParseText(&geology, "world time auto") == DEBUG_CONTROL_COMMAND_WORLD_TIME);
    assert(geology.worldTime < 0.0f);
    const char *invalidWorldTime[] = { "world time -0.1", "world time 1.1",
        "world time nan", "world time 0.5 extra", "world time" };
    for (unsigned i = 0; i < sizeof(invalidWorldTime)/sizeof(invalidWorldTime[0]); i++)
        assert(DebugControlParseText(&geology, invalidWorldTime[i]) == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "look monument ring 2 -3120 9.5 -741") ==
           DEBUG_CONTROL_COMMAND_LOOK);
    assert(geology.lookMonument && !geology.lookAt && !geology.lookRelative);
    assert(!strcmp(geology.monumentKind,"ring") && geology.monumentOrdinal==2);
    assert(geology.lookAtX==-3120 && geology.lookAtY==9.5f && geology.lookAtZ==-741);
    assert(DebugControlParseText(&geology, "look at 12 34 56") ==
           DEBUG_CONTROL_COMMAND_LOOK);
    assert(geology.lookAt && !geology.lookMonument);
    assert(geology.lookAtX == 12.0f && geology.lookAtY == 34.0f &&
           geology.lookAtZ == 56.0f);
    assert(!geology.lookRelative);
    const char *invalidLookAt[] = { "look at", "look at 1 2",
        "look at 1 2 3 extra", "look at nan 0 0", "look monument ring 0 0 0",
        "look monument ring -1 2 3 4", "look monument ring 3 2 3 4 extra",
        "look monument ring 0 1 2 nan", "look monument ring 0 1 2 1000001" };
    for (unsigned i = 0; i < sizeof(invalidLookAt)/sizeof(invalidLookAt[0]); i++)
        assert(DebugControlParseText(&geology, invalidLookAt[i]) ==
               DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "look 0 0") ==
           DEBUG_CONTROL_COMMAND_LOOK);
    assert(!geology.lookAt);
    assert(DebugControlParseText(&geology, "cga inspect") ==
           DEBUG_CONTROL_COMMAND_CGA_INSPECT);
    assert(geology.cgaRadius == 2);
    assert(DebugControlParseText(&geology, "cga inspect 4") ==
           DEBUG_CONTROL_COMMAND_CGA_INSPECT);
    assert(geology.cgaRadius == 4);
    assert(DebugControlParseText(&geology, "cga visible") ==
           DEBUG_CONTROL_COMMAND_CGA_VISIBLE);
    assert(geology.cgaRadius == 2);
    assert(DebugControlParseText(&geology, "cga visible 1") ==
           DEBUG_CONTROL_COMMAND_CGA_VISIBLE);
    assert(geology.cgaRadius == 1);
    const char *invalidCga[] = { "cga inspect 0", "cga inspect 5",
        "cga visible 0", "cga visible 5", "cga inspect 2 extra",
        "cga visible 2 extra", "cga inspect nope", "cga nope" };
    for (unsigned i = 0; i < sizeof(invalidCga)/sizeof(invalidCga[0]); i++)
        assert(DebugControlParseText(&geology, invalidCga[i]) ==
               DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "landform inspect") == DEBUG_CONTROL_COMMAND_LANDFORM_INSPECT);
    assert(DebugControlParseText(&geology, "landform find river 16384") == DEBUG_CONTROL_COMMAND_LANDFORM_FIND);
    assert(geology.landformRadius == 16384 && !strcmp(geology.landformType, "river"));
    assert(DebugControlParseText(&geology, "landform find terrace 4096") == DEBUG_CONTROL_COMMAND_LANDFORM_FIND);
    assert(DebugControlParseText(&geology, "landform find mouth 8192") == DEBUG_CONTROL_COMMAND_LANDFORM_FIND);
    assert(!strcmp(geology.landformType, "mouth") && geology.landformRadius == 8192);
    const char *invalidLandform[] = { "landform find river 0", "landform find river -1",
        "landform find river 16385", "landform find river 1.5", "landform find river 4294967297",
        "landform find river 2 extra", "landform find nonsense 10", "landform inspect extra" };
    for (unsigned i = 0; i < sizeof(invalidLandform) / sizeof(*invalidLandform); i++)
        assert(DebugControlParseText(&geology, invalidLandform[i]) == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "geology deposition mountain") == DEBUG_CONTROL_COMMAND_GEOLOGY_MOUNTAIN);
    assert(DebugControlParseText(&geology, "geology history") == DEBUG_CONTROL_COMMAND_GEOLOGY_HISTORY);
    assert(geology.historyCellSize == 4);
    assert(DebugControlParseText(&geology, "geology history 2") == DEBUG_CONTROL_COMMAND_GEOLOGY_HISTORY);
    assert(geology.historyCellSize == 2);
    assert(DebugControlParseText(&geology, "geology history 8") == DEBUG_CONTROL_COMMAND_GEOLOGY_HISTORY);
    assert(geology.historyCellSize == 8);
    assert(DebugControlParseText(&geology, "geology history 3") == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "geology history 4 extra") == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "geology find history") == DEBUG_CONTROL_COMMAND_GEOLOGY_FIND);
    assert(geology.geologyFindHistorical);
    assert(DebugControlParseText(&geology, "geology find") == DEBUG_CONTROL_COMMAND_GEOLOGY_FIND);
    assert(!geology.geologyFindHistorical);
    assert(DebugControlParseText(&geology, "geology find history face 2") ==
           DEBUG_CONTROL_COMMAND_GEOLOGY_FIND);
    assert(geology.geologyFindHistorical && geology.geologyFindFace == 2);
    assert(DebugControlParseText(&geology, "geology find history edge") ==
           DEBUG_CONTROL_COMMAND_GEOLOGY_FIND);
    assert(geology.geologyFindRegion == 1 && geology.geologyFindFace == -1);
    assert(DebugControlParseText(&geology, "geology find history polar") ==
           DEBUG_CONTROL_COMMAND_GEOLOGY_FIND);
    assert(geology.geologyFindRegion == 2 && geology.geologyFindFace == -1);
    assert(DebugControlParseText(&geology, "geology locate 3 4093 98") ==
           DEBUG_CONTROL_COMMAND_GEOLOGY_LOCATE);
    assert(geology.geologyTerrainFace == 3 && geology.geologyTerrainU == 4093 &&
           geology.geologyTerrainV == 98);
    assert(DebugControlParseText(&geology, "geology locate 6 0 0 extra") ==
           DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "geology history world") == DEBUG_CONTROL_COMMAND_GEOLOGY_HISTORY_WORLD);
    assert(DebugControlParseText(&geology, "geology history world extra") == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "geology deposition mountain extra") == DEBUG_CONTROL_COMMAND_INVALID);
    const char *deposition[] = { "geology deposition test slope", "geology deposition test basin",
        "geology deposition test overflow", "geology deposition test cooling" };
    for (unsigned i = 0; i < 4; i++) {
        assert(DebugControlParseText(&geology, deposition[i]) == DEBUG_CONTROL_COMMAND_GEOLOGY_DEPOSITION_TEST);
        assert(geology.depositionCase == i);
    }
    const char *invalidDeposition[] = { "geology deposition", "geology deposition test",
        "geology deposition test unknown", "geology deposition test slope extra" };
    for (unsigned i = 0; i < 4; i++)
        assert(DebugControlParseText(&geology, invalidDeposition[i]) == DEBUG_CONTROL_COMMAND_INVALID);
    assert(DebugControlParseText(&geology, "geology inspect") == DEBUG_CONTROL_COMMAND_GEOLOGY_INSPECT);
    assert(DebugControlParseText(&geology, "geology enabled on") == DEBUG_CONTROL_COMMAND_GEOLOGY_ENABLED);
    assert(geology.geologyEnabled);
    assert(DebugControlParseText(&geology, "geology enabled off") == DEBUG_CONTROL_COMMAND_GEOLOGY_ENABLED);
    assert(!geology.geologyEnabled);
    assert(DebugControlParseText(&geology, "geology vents") == DEBUG_CONTROL_COMMAND_GEOLOGY_VENTS);
    assert(DebugControlParseText(&geology, "geology find") == DEBUG_CONTROL_COMMAND_GEOLOGY_FIND);
    assert(DebugControlParseText(&geology, "geology force eruption 0.8 100") == DEBUG_CONTROL_COMMAND_GEOLOGY_FORCE);
    assert(geology.geologyTicks == 100u && geology.geologyIntensity == 0.8f);
    assert(DebugControlParseText(&geology, "geology step 120") == DEBUG_CONTROL_COMMAND_GEOLOGY_STEP);
    assert(DebugControlParseText(&geology, "geology stop 0000000708123456") == DEBUG_CONTROL_COMMAND_GEOLOGY_STOP);
    assert(geology.geologyId == UINT64_C(0x0000000708123456));
    assert(DebugControlParseText(&geology, "geology deposit ash -1 9 2 512") == DEBUG_CONTROL_COMMAND_GEOLOGY_DEPOSIT);
    assert(geology.geologyX == -1 && geology.geologyY == 9 && geology.geologyZ == 2 &&
           geology.geologyUnits == 512 && geology.geologyMaterial == 0);
    assert(DebugControlParseText(&geology, "geology deposit pumice 1 -2 3 1024") == DEBUG_CONTROL_COMMAND_GEOLOGY_DEPOSIT);
    assert(geology.geologyMaterial == 4);
    assert(DebugControlParseText(&geology, "geology inventory ash 999") == DEBUG_CONTROL_COMMAND_GEOLOGY_INVENTORY);
    assert(geology.geologyMaterial == 0 && geology.geologyUnits == 999);
    assert(DebugControlParseText(&geology, "geology inventory rhyolite 0") == DEBUG_CONTROL_COMMAND_GEOLOGY_INVENTORY);
    assert(geology.geologyMaterial == 5 && geology.geologyUnits == 0);
    const char *invalidGeology[] = { "geology force eruption nan 1",
        "geology enabled", "geology enabled true", "geology enabled on trailing",
        "geology enabled off trailing", "geology enabled 0",
        "geology find extra",
        "geology inventory ash -1", "geology inventory ash 1000", "geology inventory ash 1.5",
        "geology inventory lava 1", "geology inventory ash 1 trailing", "geology inventory ash 4294967296",
        "geology deposit ash 1 2 3 0", "geology deposit ash 1 2 3 1025",
        "geology deposit ash 1 2 3 8 extra", "geology deposit glass 1 2 3 8",
        "geology deposit ash nan 2 3 8", "geology deposit ash 1.5 2 3 8",
        "geology deposit ash 1000000 2 3 8", "geology deposit ash 184467440737095516160 2 3 8",
        "geology force eruption 1 -1", "geology force eruption 2 10",
        "geology force eruption 1 36001", "geology step 0", "geology step -1",
        "geology step 1 trailing", "geology step 4294967297",
        "geology force eruption 0.8 184467440737095516160",
        "geology force eruption 0.8x 10", "geology stop -000000000000001",
        "geology stop 0000000000000000", "geology stop 10000000708123456" };
    for (unsigned i = 0u; i < sizeof(invalidGeology) / sizeof(invalidGeology[0]); i++) {
        assert(DebugControlParseText(&geology, invalidGeology[i]) == DEBUG_CONTROL_COMMAND_INVALID);
    }
    TestDisabledControl();
    TestLongReply();
    TestCommandStream();
    TestBlockCommands();
    TestCellInspectAddressBounds();
    TestSurfacePoseCommand();
    TestFloraCommands();
    TestTerrainMapCommands();
    TestEvolutionPreviewCommand();
    TestFinalCommandWithoutNewline();
    TestAwaitLine();
    TestInvalidParameterizedCommands();
    TestEvolutionCommands();
    TestWeatherCommands();
    TestMarkerCommandsPreserveUtf8Names();
    TestCommandGroups();
    puts("debug control tests passed");
    return 0;
}
