#ifndef VOXELCRAFT_HOMEWORLD_MAP_LAYOUT_H
#define VOXELCRAFT_HOMEWORLD_MAP_LAYOUT_H

#include "gameplay/map_markers.h"
#include "presentation/homeworld_map_model.h"

typedef struct HomeWorldMapLayout {
    Rectangle panel, map, sidebar, controls;
    Rectangle closeButton, zoomOutButton, zoomInButton, recenterButton;
    Rectangle globe, globeResetButton;
    bool compact;
} HomeWorldMapLayout;

typedef struct MapMarkerEditorLayout {
    Rectangle panel, input;
    Rectangle swatches[MAP_MARKER_COLOR_COUNT];
    Rectangle saveButton, cancelButton, deleteButton;
} MapMarkerEditorLayout;

HomeWorldMapLayout MapLayoutForWindow(int sw, int sh);
MapMarkerEditorLayout MapEditorLayout(const HomeWorldMapLayout *layout);
Rectangle MapSliceButton(const HomeWorldMapLayout *layout, int index);
Rectangle MapLayerButton(const HomeWorldMapLayout *layout, int index);
Rectangle MapLogButton(Rectangle map);

#endif
