#ifndef MCPSP_WORLD_DIMENSION_GEN_H
#define MCPSP_WORLD_DIMENSION_GEN_H

// Pure terrain generators for the Nether and the End. Each call fills one
// 128-high column from the seed and world coordinates only, so the result does
// not depend on the order chunks are generated in. No PSP dependencies.

#define NETHER_LAVA_LEVEL 31

#define END_CENTER_X 128
#define END_CENTER_Z 128
#define END_ISLAND_R 72
#define END_SURFACE_Y 56

void netherColumn(long seed, int x, int z, unsigned char* col);
void endColumn(long seed, int x, int z, unsigned char* col);

#endif
