/* Scaffold written by tools/probe/probe.sh new. Fill in the measurement, keep the
 * location handling as it is: the chunk comes from the scene's declared address,
 * not from arithmetic on map coordinates. */
#include "probe_support.h"

#include <stdio.h>

int main(void)
{
    ProbeContext probe;
    ProbeOpen(&probe);

    SurfaceCubeChunkKey chunk;
    ProbeChunkOf(&probe, &chunk);

    /* TODO: measure. Sample around `chunk`, and prefer values the engine already
     * tracks over anything re-derived here. */
    double sample = 0.0;
    ProbeRequireFinite("sample", sample);

    printf("PROBE %s chunk_face=%d chunk_u=%d chunk_v=%d sample=%.3f\n",
           "REPLACE_ME", (int)chunk.face, chunk.u, chunk.v, sample);

    return ProbeClose(&probe);
}
