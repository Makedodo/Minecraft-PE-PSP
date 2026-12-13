#include "client/renderer/entity/mob_label.h"
#include "world/level/level.h"
#include "world/entity/mob.h"
#include "world/entity/local_player.h"
#include "gpu/font.h"
#include <pspgu.h>
#include <cmath>
#include <cstring>

static float cx, cy, cz, cfx, cfy, cfz, cfov = 70.0f;

void mobLabelsCapture(float ex, float ey, float ez, float fx, float fy, float fz, float fovDeg) {
    cx = ex; cy = ey; cz = ez; cfx = fx; cfy = fy; cfz = fz; cfov = fovDeg;
}

static bool project(float wx, float wy, float wz, float* sx, float* sy) {
    float dx = wx - cx, dy = wy - cy, dz = wz - cz;
    float dist = dx*dx + dy*dy + dz*dz;
    if (dist > 14.0f * 14.0f) return false;
    // camera basis: forward f, right = f x up (normalised), up' = right x f
    float rx = cfy * 0.0f - cfz * 1.0f;      // f x (0,1,0) = (-fz, 0, fx)
    float rz = cfx * 1.0f - cfy * 0.0f;
    rx = -cfz; float ry = 0.0f; rz = cfx;
    float rl = sqrtf(rx*rx + rz*rz);
    if (rl < 1e-4f) return false;
    rx /= rl; rz /= rl;
    float ux = ry * cfz - 0.0f, uy = cfz * rx - cfx * rz, uz = 0.0f - ry * cfx; // r x f
    ux = ry*cfz - rz*cfy; uy = rz*cfx - rx*cfz; uz = rx*cfy - ry*cfx;
    float depth = dx*cfx + dy*cfy + dz*cfz;
    if (depth < 0.3f) return false;
    float xr = dx*rx + dz*rz;
    float yu = dx*ux + dy*uy + dz*uz;
    float th = tanf(cfov * 0.5f * 3.14159265f / 180.0f);
    float aspect = 480.0f / 272.0f;
    float ndcX = xr / (depth * th * aspect);
    float ndcY = yu / (depth * th);
    if (fabsf(ndcX) > 1.2f || fabsf(ndcY) > 1.2f) return false;
    *sx = 240.0f + ndcX * 240.0f;
    *sy = 136.0f - ndcY * 136.0f;
    return true;
}

void mobLabelsDraw(MenuState& s) {
    if (!s.haveFont || !g_level.player) return;
    sceGuDisable(GU_DEPTH_TEST);
    for (size_t i = 0; i < g_level.entities.size(); i++) {
        Entity* e = g_level.entities[i];
        if (!e || e->removed || !e->isMob() || e == g_level.player) continue;
        Mob* m = (Mob*)e;
        if (!m->hasCustomName()) continue;
        float sx, sy;
        if (!project(m->x, m->y + m->bbHeight + 0.5f, m->z, &sx, &sy)) continue;
        int w = fontTextWidth(&s.font, m->customName);
        float x = sx - w * 0.5f;
        drawRect(x - 2.0f, sy - 2.0f, (float)w + 4.0f, 11.0f, 0x66000000u);
        fontDrawTextShadow(&s.font, x, sy, m->customName, 0xFFFFFFFFu, 1.0f);
    }
    sceGuEnable(GU_DEPTH_TEST);
}
