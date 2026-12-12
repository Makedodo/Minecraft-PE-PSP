#include "client/renderer/entity/end_crystal_renderer.h"
#include "world/entity/end_crystal.h"
#include "world/level/world.h"
#include "world/level/chunk/chunk.h"
#include "gpu/texture.h"
#include "gpu/gu.h"
#include "util/mth.h"
#include <pspgu.h>
#include <pspgum.h>
#include <pspkernel.h>

extern World g_world;
extern bool g_haveTerrain;
extern Texture g_terrain;

// Atlas cell (11,1): 16px tiles in a 256px atlas.
static const float U0 = 176.0f / 256.0f, U1 = 192.0f / 256.0f;
static const float V0 = 16.0f / 256.0f,  V1 = 32.0f / 256.0f;

// Unit cube centred on the origin, half-size h, 36 vertices.
static int buildCube(ChunkVertex* o, float h, unsigned int col) {
    static const float F[6][4][3] = {
        {{-1,-1, 1},{ 1,-1, 1},{ 1, 1, 1},{-1, 1, 1}},
        {{ 1,-1,-1},{-1,-1,-1},{-1, 1,-1},{ 1, 1,-1}},
        {{-1,-1,-1},{-1,-1, 1},{-1, 1, 1},{-1, 1,-1}},
        {{ 1,-1, 1},{ 1,-1,-1},{ 1, 1,-1},{ 1, 1, 1}},
        {{-1, 1, 1},{ 1, 1, 1},{ 1, 1,-1},{-1, 1,-1}},
        {{-1,-1,-1},{ 1,-1,-1},{ 1,-1, 1},{-1,-1, 1}},
    };
    static const float UV[4][2] = {{U0,V1},{U1,V1},{U1,V0},{U0,V0}};
    static const int idx[6] = {0,1,2, 0,2,3};
    int n = 0;
    for (int f = 0; f < 6; f++)
        for (int k = 0; k < 6; k++) {
            int c = idx[k];
            o[n].u = UV[c][0]; o[n].v = UV[c][1];
            o[n].color = col;
            o[n].x = F[f][c][0] * h; o[n].y = F[f][c][1] * h; o[n].z = F[f][c][2] * h;
            n++;
        }
    return n;
}

void EndCrystalRenderer::render(Entity* entity, float x, float y, float z, float, float a) {
    if (!g_haveTerrain) return;
    EndCrystal* c = (EndCrystal*)entity;

    ChunkVertex* mesh = (ChunkVertex*)guFrameAlloc(72 * sizeof(ChunkVertex));
    if (!mesh) return;
    buildCube(mesh,       0.30f, 0xFFFFFFFFu);   // inner core
    buildCube(mesh + 36,  0.50f, 0xCCFFFFFFu);   // outer shell

    float t = c->time + a;
    float bob = sinf(t * 0.1f) * 0.15f;

    ScePspFVector3 tr = { x - g_relBaseX, y - g_relBaseY + bob, z - g_relBaseZ };
    float rot = t * 0.07f;
    sceGumMatrixMode(GU_MODEL);

    // Draw core and shell with different spin.
    for (int pass = 0; pass < 2; pass++) {
        sceGumPushMatrix();
        sceGumLoadIdentity();
        sceGumTranslate(&tr);
        ScePspFVector3 r = { 0.6f * rot * (pass ? 1.0f : -1.5f), rot * (pass ? 1.0f : -1.5f), 0.3f * rot };
        sceGumRotateXYZ(&r);
        textureBind(&g_terrain);
        sceGumDrawArray(GU_TRIANGLES,
                        GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                        36, 0, mesh + pass * 36);
        sceGumPopMatrix();
    }
}
