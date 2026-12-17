#include "presentation/homeworld_map_layout.h"

#include <math.h>

// The map, pointer hit testing and log opener share the same rectangles.
// Leave wide charts at their original scale and use the larger of the two
// possible chart squares when the window needs the compact controls.
HomeWorldMapLayout MapLayoutForWindow(int sw, int sh)
{
    float margin = sw < 900 || sh < 700 ? 10 : 16;
    Rectangle panel = {margin, margin, sw-2*margin, sh-2*margin};
    bool compact = sw < 900 || sh < 700;
    Rectangle map, sidebar, globe, controls;
    if (!compact) {
        float height = panel.height-92;
        float size = fminf(panel.width-298, height);
        map = (Rectangle){margin+24, margin+68+(height-size)*.5f, size, size};
        sidebar = (Rectangle){map.x+size+24, margin+68, panel.width-size-64, panel.height-88};
        float diameter = fminf(320, fmaxf(128, fminf(sidebar.width*.48f, sidebar.height*.31f)));
        globe = (Rectangle){sidebar.x+(sidebar.width-diameter)*.5f, sidebar.y+18, diameter, diameter};
        controls = (Rectangle){sidebar.x, globe.y+diameter+8, sidebar.width,
                               sidebar.height-diameter-26};
    } else {
        float side = fminf(panel.width-fminf(244, panel.width*.52f), panel.height-74);
        float below = fminf(panel.width-28, panel.height-246);
        if (side >= below) {
            float size = floorf(side);
            map = (Rectangle){margin+8, margin+62, size, size};
            sidebar = (Rectangle){map.x+size+8, map.y, panel.width-size-24, panel.height-74};
            float top = sidebar.height < 190 ? 0 : 18;
            float reserve = sidebar.height < 190 ? 80 : sidebar.height < 266 ? 114 : 172;
            float diameter = fminf(204, fminf(sidebar.width, sidebar.height-reserve-top-8));
            globe = (Rectangle){sidebar.x+(sidebar.width-diameter)*.5f, sidebar.y+top, diameter, diameter};
            controls = (Rectangle){sidebar.x, globe.y+diameter+8, sidebar.width,
                                   sidebar.height-top-diameter-8};
        } else {
            map = (Rectangle){margin+(panel.width-below)*.5f, margin+62, below, below};
            sidebar = (Rectangle){margin+14, map.y+below+12, panel.width-28, panel.height-below-84};
            float diameter = fminf(204, fminf(sidebar.width-210, sidebar.height-24));
            globe = (Rectangle){sidebar.x, sidebar.y+18, diameter, diameter};
            controls = (Rectangle){globe.x+diameter+12, sidebar.y,
                                    sidebar.width-diameter-12, sidebar.height};
        }
    }
    float inset = map.width < 160 ? 5 : 10;
    return (HomeWorldMapLayout){
        .panel = panel, .map = map, .sidebar = sidebar, .controls = controls,
        .closeButton = {margin+panel.width-42, margin+13, 28, 28},
        .zoomOutButton = {map.x+inset, map.y+10, 30, 30},
        .zoomInButton = {map.x+inset+34, map.y+10, 30, 30},
        .recenterButton = {map.x+map.width-inset-30, map.y+10, 30, 30},
        .globe = globe,
        .globeResetButton = {globe.x+globe.width-25, globe.y+5, 21, 21},
        .compact = compact
    };
}

Rectangle MapLogButton(Rectangle map)
{
    float left = map.width < 160 ? 73 : 82;
    return (Rectangle){map.x+left, map.y+10, map.width < 245 ? 30 : 110, 30};
}

Rectangle MapSliceButton(const HomeWorldMapLayout *layout, int index)
{
    Rectangle panel = layout->panel;
    if (panel.width < 560) {
        float width = (panel.width-60)/MAP_SLICE_COUNT;
        return (Rectangle){panel.x+8+index*width, panel.y+30, width-4, 26};
    }
    float width = fminf(108, (panel.width-320)/MAP_SLICE_COUNT);
    return (Rectangle){panel.x+panel.width-65-(MAP_SLICE_COUNT-index)*width,
                       panel.y+16, width-4, 32};
}

Rectangle MapLayerButton(const HomeWorldMapLayout *layout, int index)
{
    Rectangle controls = layout->controls;
    bool low = controls.height < 110;
    float gap = layout->compact ? 6 : 8;
    float width = (controls.width-gap)*.5f;
    float y = controls.y+(low ? 0 : layout->compact ? 24 : 26);
    return (Rectangle){controls.x+(index%2)*(width+gap), y+(index/2)*(low ? 26 : 28),
                       index == 4 ? controls.width : width, 24};
}

MapMarkerEditorLayout MapEditorLayout(
    const HomeWorldMapLayout *layout)
{
    float width = fminf(430.0f, layout->panel.width - 28.0f);
    float height = 236.0f;
    Rectangle panel = {
        layout->panel.x + (layout->panel.width - width) * 0.5f,
        layout->panel.y + (layout->panel.height - height) * 0.5f,
        width, height
    };
    float button = fminf(82, (panel.width-60)/3);
    MapMarkerEditorLayout editor = {
        .panel = panel,
        .input = { panel.x + 24.0f, panel.y + 66.0f,
                   panel.width - 48.0f, 42.0f },
        .deleteButton = { panel.x + 24.0f, panel.y + 182.0f,
                          button, 34.0f },
        .cancelButton = { panel.x + panel.width - 30 - 2*button,
                          panel.y + 182.0f, button, 34.0f },
        .saveButton = { panel.x + panel.width - 24 - button,
                        panel.y + 182.0f, button, 34.0f }
    };
    float swatchSize = 28.0f;
    float swatchGap = 10.0f;
    float total = (float)MAP_MARKER_COLOR_COUNT * swatchSize +
                  (float)(MAP_MARKER_COLOR_COUNT - 1) * swatchGap;
    float startX = panel.x + (panel.width - total) * 0.5f;
    for (int i = 0; i < MAP_MARKER_COLOR_COUNT; i++) {
        editor.swatches[i] = (Rectangle){
            startX + (float)i * (swatchSize + swatchGap), panel.y + 130.0f,
            swatchSize, swatchSize
        };
    }
    return editor;
}
