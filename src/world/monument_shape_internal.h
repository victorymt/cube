#ifndef VOXELCRAFT_MONUMENT_SHAPE_INTERNAL_H
#define VOXELCRAFT_MONUMENT_SHAPE_INTERNAL_H
#include "world/monument_shape.h"

typedef struct Mason {
    const MonumentSite *site;
    MonumentShape *shape;
    float x, y, z;
} Mason;

void MonumentGroupAt(Mason *m, float x, float y, float z);
void MonumentBox(Mason *m, MonumentDetail detail, MonumentFinish finish,
                 float x, float y, float z, float w, float h, float d);
void MonumentTilt(Mason *m, MonumentDetail detail, MonumentFinish finish,
                  float x, float y, float z, float w, float h, float d, float angle);
void MonumentBrace(Mason *m, MonumentDetail detail, MonumentFinish finish,
                   float a, float b, float x, float y, float z, float w, float d);
void MonumentHall(Mason *m, float x, float y, float z);
void MonumentRuins(Mason *m, float x, float y, float z, uint32_t key);
void MonumentRing(Mason *m);
void MonumentCrossing(Mason *m);
void MonumentMachine(Mason *m);
void MonumentWreck(Mason *m);
void MonumentCitadel(Mason *m);
void MonumentSpire(Mason *m);
void MonumentArc(Mason *m);

#endif
