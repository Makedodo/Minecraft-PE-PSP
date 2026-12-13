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
    A_IRONPICK, A_DIAMOND, A_OBSIDIAN, A_NETHER, A_END, A_COUNT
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

static const char* savePath() { return assetPath("achievements.dat"); }

static void save() {
    FILE* f = fopen(savePath(), "w");
    if (!f) return;
    for (int i = 0; i < A_COUNT; i++) if (s_done[i]) fprintf(f, "%d\n", i);
    fclose(f);
}

void achInit() {
    if (s_loaded) return;
    s_loaded = true;
    FILE* f = fopen(savePath(), "r");
    if (!f) return;
    int v;
    while (fscanf(f, "%d", &v) == 1) if (v >= 0 && v < A_COUNT) s_done[v] = true;
    fclose(f);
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

void achListDraw(MenuState& s) {
    if (!s.haveFont) return;
    achInit();
    sceGuDisable(GU_DEPTH_TEST);
    drawRect(0.0f, 0.0f, 480.0f, 272.0f, 0xD0000000u);
    char title[64];
    snprintf(title, sizeof title, "Achievements  %d/%d", achUnlockedCount(), A_COUNT);
    fontDrawTextShadow(&s.font, 20.0f, 14.0f, title, 0xFFFFFFFFu, 2.0f);
    const float ROW = 40.0f;
    for (int r = 0; r < 5; r++) {
        int i = s_scroll + r;
        if (i >= A_COUNT) break;
        float y = 48.0f + r * ROW;
        bool d = s_done[i];
        drawRect(20.0f, y, 440.0f, ROW - 4.0f, d ? 0x80206020u : 0x80303030u);
        fontDrawTextShadow(&s.font, 28.0f, y + 6.0f, kAch[i].name,
                           d ? 0xFF55FF55u : 0xFFAAAAAAu, 1.5f);
        fontDrawTextShadow(&s.font, 28.0f, y + 22.0f, kAch[i].desc, 0xFFCCCCCCu, 1.0f);
    }
    fontDrawTextShadow(&s.font, 20.0f, 256.0f, "Up/Down: scroll   X/O: back", 0xFFAAAAAAu, 1.0f);
    sceGuEnable(GU_DEPTH_TEST);
}
