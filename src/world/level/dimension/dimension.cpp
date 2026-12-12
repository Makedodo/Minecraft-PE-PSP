#include "world/level/dimension/dimension.h"
#include "world/level/dimension/dimension_gen.h"
#include "world/level/world.h"
#include "world/level/level.h"
#include "world/level/chunk/chunk.h"
#include "world/entity/local_player.h"
#include "world/entity/end_crystal.h"
#include "net/net.h"
#include "world/inventory/inventory.h"
#include "client/player/player_state.h"

#include <pspiofilemgr.h>
#include <stdio.h>
#include <math.h>

extern void guiChatMessage(const char* msg);

namespace Dimension {

static int     s_current = OVERWORLD;
static bool    s_pending = false;
static int     s_target = OVERWORLD;
static Arrival s_how = ARRIVE_SPAWN;
static int     s_portalTicks = 0;
static bool    s_mustLeave = false;

int  current()    { return s_current; }
void set(int dim) { s_current = (dim == NETHER || dim == END) ? dim : OVERWORLD; }

void folder(const char* root, int dim, char* out, size_t cap) {
    if (dim == OVERWORLD) { snprintf(out, cap, "%s", root); return; }
    snprintf(out, cap, "%s/DIM%d", root, dim);
    sceIoMkdir(out, 0777);
}

void request(int dim, Arrival how) {
    if (s_pending) return;
    s_pending = true;
    s_target = dim;
    s_how = how;
}
bool pending() { return s_pending; }
int  target()  { return s_target; }
void cancel()  { s_pending = false; s_portalTicks = 0; s_mustLeave = false; }

// ---- building blocks -------------------------------------------------------

static void put(World* w, int x, int y, int z, unsigned char id, unsigned char data = 0) {
    if (y < 0 || y >= WORLD_H || x < 0 || z < 0 || x >= WORLD_W || z >= WORLD_D) return;
    if (!worldReady(w, x, z)) return;
    blockPut(w, x, y, z, id);
    worldDataPut(w, worldIndex(w, x, y, z), data);
    worldSlot(w, x >> 4, z >> 4)->unsaved = true;
}

static void relightAround(World* w, int x, int z) {
    for (int dz = -1; dz <= 1; dz++)
        for (int dx = -1; dx <= 1; dx++) {
            const int cx = (x >> 4) + dx, cz = (z >> 4) + dz;
            if (worldChunkInBounds(cx, cz) && worldChunkReady(w, cx, cz))
                worldInitChunkLight(w, cx, cz);
        }
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// Nearest existing nether portal within 16 blocks, bottom cell.
static bool findPortal(World* w, int x, int z, int* ox, int* oy, int* oz) {
    int best = 0x7FFFFFFF;
    for (int px = x - 16; px <= x + 16; px++)
        for (int pz = z - 16; pz <= z + 16; pz++) {
            if (px < 0 || pz < 0 || px >= WORLD_W || pz >= WORLD_D) continue;
            for (int py = 1; py < WORLD_H; py++) {
                if (worldBlock(w, px, py, pz) != BLOCK_PORTAL) continue;
                if (worldData(w, px, py, pz) == PORTAL_END) continue;
                const int d = (px - x) * (px - x) + (pz - z) * (pz - z);
                if (d < best) { best = d; *ox = px; *oy = py; *oz = pz; }
                break;
            }
        }
    return best != 0x7FFFFFFF;
}

static int portalFloor(World* w, int x, int z) {
    if (s_current == NETHER) {
        for (int y = NETHER_LAVA_LEVEL + 2; y < 110; y++) {
            const unsigned char under = worldBlock(w, x, y - 1, z);
            if (under != BLOCK_AIR && !isLiquidId(under) &&
                worldBlock(w, x, y, z) == BLOCK_AIR &&
                worldBlock(w, x, y + 1, z) == BLOCK_AIR &&
                worldBlock(w, x, y + 2, z) == BLOCK_AIR) return y;
        }
        return 64;
    }
    for (int y = WORLD_H - 1; y > 0; y--)
        if (worldBlock(w, x, y, z) != BLOCK_AIR) return clampi(y + 1, 2, WORLD_H - 6);
    return 64;
}

static void buildPortal(World* w, int x, int y, int z) {
    // Standing room and a floor on both sides of the frame.
    for (int dx = -1; dx <= 2; dx++)
        for (int dz = -1; dz <= 1; dz++) {
            put(w, x + dx, y - 1, z + dz, BLOCK_OBSIDIAN);
            for (int dy = 0; dy < 3; dy++) put(w, x + dx, y + dy, z + dz, BLOCK_AIR);
        }
    for (int dx = -1; dx <= 2; dx++) put(w, x + dx, y + 3, z, BLOCK_OBSIDIAN);
    for (int dy = 0; dy < 3; dy++) {
        put(w, x - 1, y + dy, z, BLOCK_OBSIDIAN);
        put(w, x + 2, y + dy, z, BLOCK_OBSIDIAN);
        put(w, x,     y + dy, z, BLOCK_PORTAL, PORTAL_X);
        put(w, x + 1, y + dy, z, BLOCK_PORTAL, PORTAL_X);
    }
}

static void placePlayer(float x, int feetY, float z) {
    LocalPlayer* p = g_level.player;
    p->x = x;
    p->y = feetY + PLAYER_EYE;
    p->z = z;
    p->xd = p->yd = p->zd = 0.0f;
    p->fallDistance = 0.0f;
    p->onFire = 0;
    p->sleeping = false;
}

void arrive(World* w) {
    LocalPlayer* p = g_level.player;
    s_pending = false;
    s_portalTicks = 0;
    s_mustLeave = false;

    if (s_how == ARRIVE_END) {
        const int x = END_CENTER_X + 56, z = END_CENTER_Z;
        const int y = END_SURFACE_Y + 4;
        // First visit only (the platform is saved with the dimension).
        const bool firstVisit = worldBlock(w, x, y - 1, z) != BLOCK_OBSIDIAN;
        if (firstVisit) {
            for (int i = 0; i < 8; i++) {
                const float a = i * 0.785398f + 0.392699f;
                const int px = END_CENTER_X + (int)(cosf(a) * 42.0f);
                const int pz = END_CENTER_Z + (int)(sinf(a) * 42.0f);
                const int h = 74 + ((i * 5) % 8) * 4;
                g_level.addEntity(new EndCrystal(&g_level, px + 0.5f, h + 2.5f, pz + 0.5f));
            }
        }
        for (int dx = -2; dx <= 2; dx++)
            for (int dz = -2; dz <= 2; dz++) {
                put(w, x + dx, y - 1, z + dz, BLOCK_OBSIDIAN);
                for (int dy = 0; dy < 3; dy++) put(w, x + dx, y + dy, z + dz, BLOCK_AIR);
            }
        relightAround(w, x, z);
        p->yRot = 90.0f;   // face the middle of the island
        placePlayer(x + 0.5f, y, z + 0.5f);
        return;
    }

    if (s_how == ARRIVE_PORTAL) {
        const int x = clampi((int)floorf(p->x), 8, WORLD_W - 9);
        const int z = clampi((int)floorf(p->z), 8, WORLD_D - 9);
        int px, py, pz;
        if (!findPortal(w, x, z, &px, &py, &pz)) {
            px = x; pz = z; py = portalFloor(w, x, z);
            buildPortal(w, px, py, pz);
            relightAround(w, px, pz);
        }
        s_mustLeave = true;
        placePlayer(px + 0.5f, py, pz + 0.5f);
        return;
    }

    // ARRIVE_SPAWN: back from the End, or respawning after a death elsewhere.
    int x = p->hasRespawnPosition() ? p->respawnX : g_level.spawnX;
    int y = p->hasRespawnPosition() ? p->respawnY : g_level.spawnY;
    int z = p->hasRespawnPosition() ? p->respawnZ : g_level.spawnZ;
    worldValidateSpawn(w, &x, &y, &z);
    if (p->health <= 0) p->health = p->getMaxHealth();
    placePlayer(x + 0.5f, y, z + 0.5f);
}

// ---- standing in a portal --------------------------------------------------

void tickPlayer() {
    LocalPlayer* p = g_level.player;
    if (!p || !g_level.w || s_pending || p->health <= 0 || Net::active()) return;

    const int x = (int)floorf(p->x);
    const int y = (int)floorf(p->y - PLAYER_EYE + 0.1f);
    const int z = (int)floorf(p->z);

    if (worldBlock(g_level.w, x, y, z) != BLOCK_PORTAL) {
        s_portalTicks = 0;
        s_mustLeave = false;
        return;
    }
    if (s_mustLeave) return;

    if (worldData(g_level.w, x, y, z) == PORTAL_END) {
        if (s_current == END) request(OVERWORLD, ARRIVE_SPAWN);
        else                  request(END, ARRIVE_END);
        return;
    }
    if (s_current == END) return;

    const int wait = p->inventory->isCreative() ? 10 : 80;
    if (++s_portalTicks == 1) guiChatMessage("The portal is pulling you in...");
    if (s_portalTicks >= wait)
        request(s_current == NETHER ? OVERWORLD : NETHER, ARRIVE_PORTAL);
}

// ---- lighting portals ------------------------------------------------------

static void fill(World* w, int x, int y, int z, unsigned char data) {
    worldSetBlockAndData(w, x, y, z, BLOCK_PORTAL, data);
    worldRebuildAroundNow(w, x, y, z);
}

// Interior of 2..8 x 3..8 inside obsidian; corners are not needed.
static bool lightNether(World* w, int x, int y, int z, int ax, int az) {
    if (worldBlock(w, x, y, z) != BLOCK_AIR) return false;
    for (int i = 0; i < 8 && worldBlock(w, x, y - 1, z) == BLOCK_AIR; i++) y--;
    for (int i = 0; i < 8 && worldBlock(w, x - ax, y, z - az) == BLOCK_AIR; i++) { x -= ax; z -= az; }

    int width = 0;
    while (width < 9 && worldBlock(w, x + ax * width, y, z + az * width) == BLOCK_AIR &&
           worldBlock(w, x + ax * width, y - 1, z + az * width) == BLOCK_OBSIDIAN) width++;
    if (width < 2 || width > 8) return false;

    int height = 0;
    for (; height < 9; height++) {
        if (worldBlock(w, x - ax, y + height, z - az) != BLOCK_OBSIDIAN) break;
        if (worldBlock(w, x + ax * width, y + height, z + az * width) != BLOCK_OBSIDIAN) break;
        int air = 0;
        while (air < width && worldBlock(w, x + ax * air, y + height, z + az * air) == BLOCK_AIR) air++;
        if (air != width) break;
    }
    if (height < 3 || height > 8) return false;
    for (int i = 0; i < width; i++)
        if (worldBlock(w, x + ax * i, y + height, z + az * i) != BLOCK_OBSIDIAN) return false;

    for (int i = 0; i < width; i++)
        for (int h = 0; h < height; h++)
            fill(w, x + ax * i, y + h, z + az * i, ax ? PORTAL_X : PORTAL_Z);
    return true;
}

// A flat 3x3 hole ringed by 12 glowstone blocks; (cx,cz) is its middle.
static bool endRing(World* w, int cx, int y, int cz) {
    for (int i = -1; i <= 1; i++) {
        if (worldBlock(w, cx + i, y, cz - 2) != BLOCK_GLOWSTONE) return false;
        if (worldBlock(w, cx + i, y, cz + 2) != BLOCK_GLOWSTONE) return false;
        if (worldBlock(w, cx - 2, y, cz + i) != BLOCK_GLOWSTONE) return false;
        if (worldBlock(w, cx + 2, y, cz + i) != BLOCK_GLOWSTONE) return false;
        for (int j = -1; j <= 1; j++) {
            const unsigned char in = worldBlock(w, cx + i, y, cz + j);
            if (in != BLOCK_AIR && in != BLOCK_FIRE) return false;
        }
    }
    return true;
}

bool tryLight(World* w, int x, int y, int z) {
    if (s_current != END) {
        for (int dx = -1; dx <= 1; dx++)
            for (int dz = -1; dz <= 1; dz++) {
                if (!endRing(w, x + dx, y, z + dz)) continue;
                for (int i = -1; i <= 1; i++)
                    for (int j = -1; j <= 1; j++) fill(w, x + dx + i, y, z + dz + j, PORTAL_END);
                worldUpdateLights(w);
                return true;
            }
        if (lightNether(w, x, y, z, 1, 0) || lightNether(w, x, y, z, 0, 1)) {
            worldUpdateLights(w);
            return true;
        }
    }
    return false;
}

}
