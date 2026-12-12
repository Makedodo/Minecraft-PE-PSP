#include "world/level/dimension/dimension_gen.h"
#include "world/level/chunk/chunk.h"

#include <math.h>
#include <string.h>

namespace {

const int SIZE = 256;

float hash3(unsigned int seed, int x, int y, int z) {
    unsigned int h = seed + (unsigned int)x * 374761393u + (unsigned int)y * 668265263u
                   + (unsigned int)z * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (float)(h & 0xFFFF) / 32767.5f - 1.0f;
}

float smooth(float t) { return t * t * (3.0f - 2.0f * t); }
float mix(float a, float b, float t) { return a + (b - a) * t; }

// Value noise in -1..1. Inputs are never negative here.
float noise3(unsigned int seed, float x, float y, float z) {
    int xi = (int)x, yi = (int)y, zi = (int)z;
    float tx = smooth(x - xi), ty = smooth(y - yi), tz = smooth(z - zi);
    float a = mix(hash3(seed, xi, yi, zi),         hash3(seed, xi + 1, yi, zi), tx);
    float b = mix(hash3(seed, xi, yi + 1, zi),     hash3(seed, xi + 1, yi + 1, zi), tx);
    float c = mix(hash3(seed, xi, yi, zi + 1),     hash3(seed, xi + 1, yi, zi + 1), tx);
    float d = mix(hash3(seed, xi, yi + 1, zi + 1), hash3(seed, xi + 1, yi + 1, zi + 1), tx);
    return mix(mix(a, b, ty), mix(c, d, ty), tz);
}

}

void netherColumn(long seedL, int x, int z, unsigned char* col) {
    const unsigned int seed = (unsigned int)seedL ^ 0x4E455448u;
    memset(col, BLOCK_AIR, CHUNK_SY);

    // The world has a fixed size: wall it in so the void past the edge is unseen.
    if (x <= 0 || z <= 0 || x >= SIZE - 1 || z >= SIZE - 1) {
        memset(col, BLOCK_BEDROCK, CHUNK_SY);
        return;
    }

    for (int y = 1; y < CHUNK_SY - 1; y++) {
        float n = noise3(seed, x / 22.0f, y / 14.0f, z / 22.0f) * 0.75f
                + noise3(seed + 1, x / 8.0f, y / 8.0f, z / 8.0f) * 0.25f;
        // Solid floor and ceiling, open middle.
        float floorBias = y < 32 ? (32 - y) / 40.0f : 0.0f;
        float roofBias  = y > 92 ? (y - 92) / 24.0f : 0.0f;
        // Solid slabs top and bottom: uniform sections cost no memory.
        if (y < 16 || y >= 112) { col[y] = BLOCK_NETHERRACK; continue; }
        if (n + floorBias + roofBias > 0.08f) col[y] = BLOCK_NETHERRACK;
        else if (y <= NETHER_LAVA_LEVEL)      col[y] = BLOCK_CALM_LAVA;
    }

    // Gravel beaches around the lava sea.
    if (noise3(seed + 2, x / 12.0f, 0.5f, z / 12.0f) > 0.5f)
        for (int y = NETHER_LAVA_LEVEL - 2; y <= NETHER_LAVA_LEVEL + 3; y++)
            if (col[y] == BLOCK_NETHERRACK) col[y] = BLOCK_GRAVEL;

    // Glowstone clusters hanging from ceilings.
    for (int y = CHUNK_SY - 8; y > NETHER_LAVA_LEVEL + 12; y--) {
        if (col[y] != BLOCK_NETHERRACK || col[y - 1] != BLOCK_AIR) continue;
        float g = noise3(seed + 3, x / 4.0f, y / 6.0f, z / 4.0f);
        if (g < 0.55f) continue;
        int len = 1 + (int)((g - 0.55f) * 10.0f);
        for (int i = 1; i <= len && col[y - i] == BLOCK_AIR; i++) col[y - i] = BLOCK_GLOWSTONE;
    }

    col[0] = BLOCK_BEDROCK;
    col[CHUNK_SY - 1] = BLOCK_NETHERRACK;
}

void endColumn(long seedL, int x, int z, unsigned char* col) {
    const unsigned int seed = (unsigned int)seedL ^ 0x00454E44u;
    memset(col, BLOCK_AIR, CHUNK_SY);

    const int dx = x - END_CENTER_X, dz = z - END_CENTER_Z;
    const float d = sqrtf((float)(dx * dx + dz * dz));
    const float edge = END_ISLAND_R + noise3(seed, x / 16.0f, 0.5f, z / 16.0f) * 8.0f;

    if (d < edge) {
        const float k = 1.0f - (d / edge) * (d / edge);
        const int top = END_SURFACE_Y + (int)(noise3(seed + 1, x / 20.0f, 0.5f, z / 20.0f) * 3.0f * k);
        const int depth = 2 + (int)(k * (22.0f + noise3(seed + 2, x / 9.0f, 0.5f, z / 9.0f) * 8.0f));
        // Sandstone stands in for End stone, which this block set does not have.
        for (int y = top - depth; y <= top; y++) col[y] = BLOCK_SANDSTONE;
    }

    // Eight obsidian pillars in a ring.
    for (int i = 0; i < 8; i++) {
        const float a = i * 0.78539816f + 0.39269908f;
        const int px = END_CENTER_X + (int)(cosf(a) * 42.0f);
        const int pz = END_CENTER_Z + (int)(sinf(a) * 42.0f);
        const int r = 2 + (i & 1);
        const int ex = x - px, ez = z - pz;
        if (ex * ex + ez * ez > r * r) continue;
        const int h = 74 + ((i * 5) % 8) * 4;
        for (int y = END_SURFACE_Y - 6; y <= h; y++) col[y] = BLOCK_OBSIDIAN;
        if (ex == 0 && ez == 0) col[h + 1] = BLOCK_GLOWSTONE;
    }

    // Exit portal in the middle: bedrock bowl with a 3x3 portal.
    const int ax = dx < 0 ? -dx : dx, az = dz < 0 ? -dz : dz;
    if (ax <= 2 && az <= 2) {
        for (int y = END_SURFACE_Y - 2; y <= END_SURFACE_Y; y++) col[y] = BLOCK_BEDROCK;
        for (int y = END_SURFACE_Y + 1; y < END_SURFACE_Y + 8; y++) col[y] = BLOCK_AIR;
        if (ax <= 1 && az <= 1) col[END_SURFACE_Y + 1] = BLOCK_PORTAL;
        else if (ax + az < 4)   col[END_SURFACE_Y + 1] = BLOCK_BEDROCK;
    }
}
