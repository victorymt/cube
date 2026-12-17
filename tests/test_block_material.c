#include "world/block_catalog.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

static void CheckMaterial(const BlockMaterial *m, bool air)
{
    assert(isfinite(m->densityKgM3) && m->densityKgM3 > 0);
    assert(isfinite(m->thermalConductivity) && m->thermalConductivity > 0);
    assert(isfinite(m->electricalConductivity) && m->electricalConductivity >= 0);
    assert(m->surface >= BLOCK_SURFACE_NONE && m->surface < BLOCK_SURFACE_COUNT);
    assert(m->acoustic >= BLOCK_ACOUSTIC_SILENT && m->acoustic < BLOCK_ACOUSTIC_COUNT);
    assert((m->surface == BLOCK_SURFACE_NONE) == air);
    assert((m->acoustic == BLOCK_ACOUSTIC_SILENT) == air);
    assert(m->hardness >= 0 && m->hardness <= 1);
    assert(m->moisture >= 0 && m->moisture <= 1);
    assert(m->manaAffinity >= 0 && m->manaAffinity <= 1);
    assert(m->response.flammability >= 0 && m->response.flammability <= 1);
}

int main(void)
{
    for (int id = BLOCK_AIR; id <= BLOCK_BUILTIN_END; ++id)
        CheckMaterial(&BlockCatalogGet((BlockType)id)->material, id == BLOCK_AIR);
    CheckMaterial(&paletteMaterial, false);
    const BlockCatalogEntry *stone = BlockCatalogGet(BLOCK_STONE);
    const BlockCatalogEntry *sand = BlockCatalogGet(BLOCK_SAND);
    const BlockCatalogEntry *wood = BlockCatalogGet(BLOCK_WOOD);
    const BlockCatalogEntry *leaves = BlockCatalogGet(BLOCK_LEAVES);
    const BlockCatalogEntry *bedrock = BlockCatalogGet(BLOCK_BEDROCK);
    assert(stone->material.response.impactResistance > sand->material.response.impactResistance);
    assert(stone->material.response.waterErodibility < sand->material.response.waterErodibility);
    assert(wood->material.response.flammability > stone->material.response.flammability);
    assert(leaves->material.response.windResistance < wood->material.response.windResistance);
    assert(bedrock->material.response.windResistance == 1.0f);
    assert(bedrock->material.response.impactResistance == 1.0f);
    const BlockMaterial *copper = &BlockCatalogGet(BLOCK_COPPER_ORE)->material;
    const BlockMaterial *glass = &BlockCatalogGet(BLOCK_GLASS)->material;
    assert(copper->electricalConductivity > stone->material.electricalConductivity);
    assert(copper->thermalConductivity > glass->thermalConductivity);
    assert(copper->acoustic == BLOCK_ACOUSTIC_METAL);
    assert(glass->hardness > wood->material.hardness);
    assert(glass->response.impactResistance < wood->material.response.impactResistance);
    assert(BlockCatalogGet(BLOCK_WET_SAND)->material.moisture > sand->material.moisture);
    assert(BlockCatalogGet(BLOCK_CRYSTAL)->material.manaAffinity > copper->manaAffinity);
    assert(BlockCatalogGet(BLOCK_PUMICE)->material.densityKgM3 <
           BlockCatalogGet(BLOCK_WATER)->material.densityKgM3);
    printf("block material tests passed, %d built-ins and %d colours\n",
           BLOCK_BUILTIN_END + 1, COLOR_BLOCK_COUNT);
    return 0;
}
