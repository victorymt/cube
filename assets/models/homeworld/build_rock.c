/* Build from the repository root as described in todo/12-natural-landscapes.md. */
#include "presentation/micro_rock.h"
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    for (int n = 16; n <= 32; n *= 2) {
        MicroRock rock;
        unsigned char *data;
        if (!MicroRockGenerate(&rock, n)) return 1;
        int size = MicroRockPack(&rock, &data);
        if (!size) return 1;
        char path[128];
        snprintf(path, sizeof(path), "assets/models/homeworld/cracked-%d.mrq", n);
        FILE *file = fopen(path, "wb");
        if (!file) { perror(path); RL_FREE(data); return 1; }
        int written = (int)fwrite(data, 1, size, file);
        RL_FREE(data);
        if (fclose(file) || written != size) return 1;
        printf("%s %d bytes\n", path, size);
    }
    return 0;
}
