#include "client/achievements/achievements.h"
#include "client/gui/hud.h"
#include "client/player/player.h"
#include "world/level/level.h"
#include "world/entity/local_player.h"
#include "world/inventory/inventory.h"
#include "world/item/item.h"
#include "world/item/item_instance.h"
#include "world/level/chunk/chunk.h"
#include "world/level/dimension/dimension.h"
#include "client/gamemode/gamemode.h"
#include "net/net.h"
#include "platform/path.h"
#include "platform/time.h"
#include "platform/audio/sound.h"
#include "gpu/font.h"
#include "gpu/gu.h"
#include <pspgu.h>
#include <pspctrl.h>
#include <cstdio>
#include <cstring>

enum {
    A_WOOD, A_COAL, A_TABLE, A_WOODPICK, A_STONEPICK, A_FURNACE, A_IRONINGOT,
    A_IRONPICK, A_DIAMOND, A_OBSIDIAN, A_NETHER, A_END, A_NAMEMOB, A_ANVIL, A_COUNT
};

struct Ach { const char* name; const char* desc; };
static const Ach kAch[A_COUNT] = {
    { "Getting Wood",          "Punch a tree until a log pops out" },
    { "Black Gold",            "Mine coal ore" },
    { "Benchmarking",          "Craft a crafting table" },
    { "Time to Mine!",         "Craft a wooden pickaxe" },
    { "Getting an Upgrade",    "Craft a stone pickaxe" },
    { "Hot Topic",             "Craft a furnace" },
    { "Acquire Hardware",      "Get an iron ingot" },
    { "Isn't It Iron Pick",    "Craft an iron pickaxe" },
    { "DIAMONDS!",             "Get a diamond" },
    { "Hard as Obsidian",      "Mine obsidian" },
    { "We Need to Go Deeper",  "Enter the Nether" },
    { "The End?",              "Enter the End" },
    { "Name Game",             "Name a mob with a name tag" },
    { "Blacksmith",            "Rename a name tag on an anvil" },
};

static bool s_done[A_COUNT];
static bool s_loaded = false;
static int  s_queue[16];
static int  s_qn = 0;
static float s_toastStart = 0.0f;
static int  s_toastId = -1;
bool g_achOpen = false;
static int  s_scroll = 0;
static int  s_tickN = 0;

static char s_root[360] = "";

static void savePath(char* out, size_t cap) { snprintf(out, cap, "%s/achievements.dat", s_root); }

static void save() {
    if (!s_root[0]) return;
    char p[400]; savePath(p, sizeof p);
    FILE* f = fopen(p, "w");
    if (!f) return;
    for (int i = 0; i < A_COUNT; i++) if (s_done[i]) fprintf(f, "%d\n", i);
    fclose(f);
}

void achInit() { s_loaded = true; }

// Progress belongs to a world: merge what that world's folder holds.
void achBindWorld(const char* worldDir) {
    if (!worldDir || !*worldDir || !strcmp(s_root, worldDir)) return;
    snprintf(s_root, sizeof s_root, "%s", worldDir);
    char p[400]; savePath(p, sizeof p);
    if (FILE* f = fopen(p, "r")) {
        int v;
        while (fscanf(f, "%d", &v) == 1) if (v >= 0 && v < A_COUNT) s_done[v] = true;
        fclose(f);
    }
    save();
}

void achReset() {
    memset(s_done, 0, sizeof s_done);
    s_root[0] = 0; s_qn = 0; s_toastId = -1; g_achOpen = false; s_scroll = 0;
}

int achCount() { return A_COUNT; }
int achUnlockedCount() { int n = 0; for (int i = 0; i < A_COUNT; i++) n += s_done[i]; return n; }

static bool enabled() {
    return g_level.player && g_gameMode && !g_gameMode->isCreative() && !Net::active();
}

static void unlock(int id) {
    achInit();
    if (id < 0 || id >= A_COUNT || s_done[id]) return;
    s_done[id] = true;
    save();
    if (s_qn < 16) s_queue[s_qn++] = id;
    char msg[96];
    snprintf(msg, sizeof msg, "Achievement: %s", kAch[id].name);
    hudChatMessage(msg);
    soundPlay("random.orb", 1.0f, 1.0f);
}

void achOnBreak(int b) {
    if (!enabled()) return;
    if (b == BLOCK_LOG) unlock(A_WOOD);
    else if (b == BLOCK_ORE_COAL) unlock(A_COAL);
    else if (b == BLOCK_OBSIDIAN) unlock(A_OBSIDIAN);
}

void achOnCraft(int r) {
    if (!enabled()) return;
    if (r == BLOCK_CRAFTING_TABLE) unlock(A_TABLE);
    else if (r == ITEM_PICKAXE_WOOD) unlock(A_WOODPICK);
    else if (r == ITEM_PICKAXE_STONE) unlock(A_STONEPICK);
    else if (r == BLOCK_FURNACE) unlock(A_FURNACE);
    else if (r == ITEM_PICKAXE_IRON) unlock(A_IRONPICK);
}

void achOnNameMob() { if (enabled()) unlock(A_NAMEMOB); }
void achOnAnvil()   { if (enabled()) unlock(A_ANVIL); }

static bool hasItem(int id) {
    Inventory* inv = g_level.player->inventory;
    int n = inv->getContainerSize();
    for (int i = 0; i < n; i++) {
        ItemInstance* it = inv->getItem(i);
        if (it && !it->isNull() && it->id == id && it->count > 0) return true;
    }
    return false;
}

void achTick() {
    if (!enabled()) return;
    int d = Dimension::current();
    if (d == Dimension::NETHER) unlock(A_NETHER);
    else if (d == Dimension::END) unlock(A_END);
    if (++s_tickN < 20) return;
    s_tickN = 0;
    if (!s_done[A_IRONINGOT] && hasItem(ITEM_IRON_INGOT)) unlock(A_IRONINGOT);
    if (!s_done[A_DIAMOND] && hasItem(ITEM_DIAMOND)) unlock(A_DIAMOND);
}

void achDrawToast(MenuState& s) {
    if (!s.haveFont) return;
    float now = gameSeconds();
    if (s_toastId < 0) {
        if (s_qn == 0) return;
        s_toastId = s_queue[0];
        for (int i = 1; i < s_qn; i++) s_queue[i - 1] = s_queue[i];
        s_qn--;
        s_toastStart = now;
    }
    float t = now - s_toastStart;
    if (t > 4.0f) { s_toastId = -1; return; }
    float slide = t < 0.4f ? t / 0.4f : (t > 3.6f ? (4.0f - t) / 0.4f : 1.0f);
    const float W = 170.0f, H = 30.0f;
    float x = 480.0f - W * slide, y = 8.0f;
    sceGuDisable(GU_DEPTH_TEST);
    drawRect(x, y, W, H, 0xE0000000u);
    drawRect(x, y, W, 1.0f, 0xFFA0A0A0u);
    drawRect(x, y + H - 1.0f, W, 1.0f, 0xFFA0A0A0u);
    drawRect(x, y, 1.0f, H, 0xFFA0A0A0u);
    fontDrawTextShadow(&s.font, x + 6.0f, y + 4.0f, "Achievement get!", 0xFF55FFFFu, 1.0f);
    fontDrawTextShadow(&s.font, x + 6.0f, y + 16.0f, kAch[s_toastId].name, 0xFFFFFFFFu, 1.0f);
    sceGuEnable(GU_DEPTH_TEST);
}

void achListInput(unsigned int pressed) {
    if (pressed & (PSP_CTRL_CIRCLE | PSP_CTRL_CROSS | PSP_CTRL_SELECT)) {
        soundPlay("random.click", 1.0f, 1.0f);
        g_achOpen = false; return;
    }
    if ((pressed & PSP_CTRL_UP) && s_scroll > 0) s_scroll--;
    if ((pressed & PSP_CTRL_DOWN) && s_scroll < A_COUNT - 5) s_scroll++;
}

static void frame(float x, float y, float w, float h, unsigned int fill, unsigned int edge) {
    drawRect(x, y, w, h, edge);
    drawRect(x + 1.0f, y + 1.0f, w - 2.0f, h - 2.0f, fill);
}

void achListDraw(MenuState& s) {
    if (!s.haveFont) return;
    sceGuDisable(GU_DEPTH_TEST);
    drawRect(0.0f, 0.0f, 480.0f, 272.0f, 0xF0101010u);

    char title[64];
    snprintf(title, sizeof title, "Achievements");
    float tw = fontTextWidth(&s.font, title) * 1.5f;
    fontDrawTextShadow(&s.font, (480.0f - tw) * 0.5f, 12.0f, title, 0xFFFFFFFFu, 1.5f);

    // progress bar
    const float BX = 90.0f, BW = 300.0f, BY = 36.0f;
    int got = achUnlockedCount();
    frame(BX, BY, BW, 10.0f, 0xFF202020u, 0xFF606060u);
    drawRect(BX + 1.0f, BY + 1.0f, (BW - 2.0f) * got / (float)A_COUNT, 8.0f, 0xFF40C040u);
    char pc[32]; snprintf(pc, sizeof pc, "%d / %d", got, A_COUNT);
    float pw = fontTextWidth(&s.font, pc);
    fontDrawTextShadow(&s.font, (480.0f - pw) * 0.5f, BY + 1.0f, pc, 0xFFFFFFFFu, 1.0f);

    const float RX = 40.0f, RW = 400.0f, RH = 34.0f, RY = 56.0f, GAP = 4.0f;
    for (int r = 0; r < 5; r++) {
        int i = s_scroll + r;
        if (i >= A_COUNT) break;
        float y = RY + r * (RH + GAP);
        bool d = s_done[i];
        frame(RX, y, RW, RH, d ? 0xFF1E3A1Eu : 0xFF262626u, d ? 0xFF58B858u : 0xFF484848u);
        // status box
        frame(RX + 6.0f, y + 7.0f, 20.0f, 20.0f, d ? 0xFF40C040u : 0xFF303030u, d ? 0xFF90F090u : 0xFF585858u);
        if (d) { drawRect(RX + 11.0f, y + 16.0f, 4.0f, 3.0f, 0xFFFFFFFFu);
                 drawRect(RX + 14.0f, y + 12.0f, 3.0f, 9.0f, 0xFFFFFFFFu);
                 drawRect(RX + 17.0f, y + 10.0f, 4.0f, 3.0f, 0xFFFFFFFFu); }
        fontDrawTextShadow(&s.font, RX + 34.0f, y + 6.0f, kAch[i].name,
                           d ? 0xFFFFFFFFu : 0xFFB0B0B0u, 1.0f);
        fontDrawTextShadow(&s.font, RX + 34.0f, y + 19.0f, kAch[i].desc,
                           d ? 0xFFA8E0A8u : 0xFF808080u, 1.0f);
    }
    // scrollbar
    if (A_COUNT > 5) {
        const float SX = RX + RW + 6.0f, SH = 5 * (RH + GAP) - GAP;
        drawRect(SX, RY, 4.0f, SH, 0xFF303030u);
        float th = SH * 5.0f / A_COUNT;
        drawRect(SX, RY + (SH - th) * s_scroll / (float)(A_COUNT - 5), 4.0f, th, 0xFFA0A0A0u);
    }
    sceGuEnable(GU_DEPTH_TEST);
}
