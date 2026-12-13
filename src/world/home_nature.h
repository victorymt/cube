#ifndef VOXELCRAFT_HOME_NATURE_H
#define VOXELCRAFT_HOME_NATURE_H

/* Load before starting terrain workers and release after joining them. */
#define HOME_NATURE_PATH "assets/models/homeworld/nature.glb"
int HomeNatureLoad(const char *path);
void HomeNatureUnload(void);

#endif
