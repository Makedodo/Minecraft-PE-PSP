#include "world/xp/xp.h"
#include "platform/time.h"
#include "client/gui/hud.h"
#include "client/gamemode/gamemode.h"
#include "client/player/player.h"
#include "world/level/level.h"
#include "world/level/chunk/chunk.h"
#include "gpu/font.h"
#include "net/net.h"
#include <pspgu.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>

static int  s_total = 0;               // total points
static char s_root[360] = "";
static float s_flash = 0.0f;

static int need(int level) { return 7 + level * 3; }   // points to go from `level` to level+1

static void split(int* level, int* rem) {
    int l = 0, t = s_total;
    while (t >= need(l)) { t -= need(l); l++; }
    *level = l; *rem = t;
}

int xpLevel() { int l, r; split(&l, &r); return l; }
float xpProgress() { int l, r; split(&l, &r); return (float)r / need(l); }

void xpSave() {
    if (!s_root[0]) return;
    char p[400]; snprintf(p, sizeof p, "%s/xp.dat", s_root);
    FILE* f = fopen(p, "w");
    if (!f) return;
    fprintf(f, "%d\n", s_total);
    fclose(f);
}

void xpBindWorld(const char* dir) {
    if (!dir || !*dir || !strcmp(s_root, dir)) return;
    snprintf(s_root, sizeof s_root, "%s", dir);
    char p[400]; snprintf(p, sizeof p, "%s/xp.dat", s_root);
    if (FILE* f = fopen(p, "r")) {
        int v = 0;
        if (fscanf(f, "%d", &v) == 1 && v > s_total) s_total = v;
        fclose(f);
    }
    xpSave();
}

void xpReset() { s_total = 0; s_root[0] = 0; }

static bool on() {
    return g_level.player && g_gameMode && !g_gameMode->isCreative() && !Net::active();
}

void xpAdd(int n) {
    if (n <= 0 || !on()) return;
    s_total += n;
    s_flash = gameSeconds();
    xpSave();
}

bool xpSpendLevels(int n) {
    if (n <= 0) return true;
    int l = xpLevel();
    if (l < n) return false;
    int pts = 0;
    for (int i = 0; i < l - n; i++) pts += need(i);
    int l2, r; split(&l2, &r);
    s_total = pts + (int)(xpProgress() * need(l - n));
    xpSave();
    return true;
}

void xpOnKill(int, bool hostile) {
    xpAdd(hostile ? 5 : 1 + rand() % 3);
}

void xpOnBreak(int b) {
    if (b == BLOCK_ORE_COAL)          xpAdd(1 + rand() % 2);
    else if (b == BLOCK_ORE_DIAMOND)  xpAdd(3 + rand() % 5);
    else if (b == BLOCK_ORE_LAPIS)    xpAdd(2 + rand() % 4);
    else if (b == BLOCK_ORE_REDSTONE) xpAdd(1 + rand() % 5);
}

void xpDrawBar(MenuState& s) {
    if (!s.haveFont || !on()) return;
    const float BW = hudHotbarWidth(), BX = (480.0f - BW) * 0.5f, BY = hudHotbarTop() - 5.0f;
    sceGuDisable(GU_DEPTH_TEST);
    drawRect(BX - 1.0f, BY - 1.0f, BW + 2.0f, 5.0f, 0xFF000000u);
    drawRect(BX, BY, BW, 3.0f, 0xFF303030u);
    drawRect(BX, BY, BW * xpProgress(), 3.0f, 0xFF40E040u);
    int l = xpLevel();
    if (l > 0) {
        char t[8]; snprintf(t, sizeof t, "%d", l);
        float w = fontTextWidth(&s.font, t);
        fontDrawTextShadow(&s.font, BX - w - 4.0f, BY - 3.0f, t, 0xFF80FF20u, 1.0f);
    }
    sceGuEnable(GU_DEPTH_TEST);
}
