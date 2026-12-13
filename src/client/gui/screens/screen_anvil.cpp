#include "client/gui/screens/screen.h"
#include "client/gui/hud.h"
#include "client/gamemode/gamemode.h"
#include "client/achievements/achievements.h"
#include "world/level/level.h"
#include "world/entity/local_player.h"
#include "world/inventory/inventory.h"
#include "world/item/item.h"
#include "world/item/item_instance.h"
#include "world/enchant/enchant.h"
#include "world/nametag/nametag.h"
#include "world/xp/xp.h"
#include "platform/audio/sound.h"
#include "gpu/font.h"
#include "gpu/gu.h"
#include <pspgu.h>
#include <pspctrl.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

bool g_anvilOpen = false;
static int  s_mode = 0;           // 0 rename tag, 1 imbue book, 2 apply book
static char s_msg[64] = "";
static const char* kModes[3] = { "Rename", "Make Book", "Enchant" };

struct Plan {
    bool ok;
    int  cost;
    int  bookSlot;
    ItemInstance in, book, out;
    char why[64];
};

static bool creative() { return g_gameMode && g_gameMode->isCreative(); }

static Plan makePlan() {
    Plan p; memset(&p, 0, sizeof p);
    p.bookSlot = -1;
    Inventory* inv = g_level.player->inventory;
    ItemInstance* sel = inv->getSelected();
    if (sel && !sel->isNull()) { p.in = *sel; p.in.count = 1; }

    if (s_mode == 0) {
        p.cost = 1;
        if (p.in.isNull() || p.in.id != ITEM_NAME_TAG) { strcpy(p.why, "Hold a Name Tag"); return p; }
        p.out = p.in; p.ok = true;
        strcpy(p.why, "Choose a new name");
    } else if (s_mode == 1) {
        p.cost = 4;
        if (p.in.isNull() || p.in.id != ITEM_BOOK) { strcpy(p.why, "Hold a Book"); return p; }
        p.out = ItemInstance(ITEM_ENCHANTED_BOOK, 1, 0);
        p.ok = true;
        strcpy(p.why, "Random enchantment");
    } else {
        if (p.in.isNull() || toolKind(p.in.id) == TOOL_NONE) {
            Item* it = p.in.isNull() ? 0 : p.in.getItem();
            if (!it || it->maxDamage <= 0) { strcpy(p.why, "Hold a tool or sword"); return p; }
        }
        int n = inv->getContainerSize();
        for (int i = 0; i < n; i++) {
            ItemInstance* b = inv->getItem(i);
            if (b && !b->isNull() && b->id == ITEM_ENCHANTED_BOOK && b->data) {
                if (enchCanApply(p.in.id, enchId((unsigned char)b->data))) { p.bookSlot = i; break; }
            }
        }
        if (p.bookSlot < 0) { strcpy(p.why, "Need a fitting Enchanted Book"); return p; }
        p.book = *inv->getItem(p.bookSlot); p.book.count = 1;
        int be = p.book.data, bl = enchLvl((unsigned char)be);
        int cur = enchId(p.in.ench) == enchId((unsigned char)be) ? enchLvl(p.in.ench) : 0;
        int nl = (cur == bl) ? bl + 1 : (bl > cur ? bl : cur);
        if (nl > 3) nl = 3;
        if (cur && nl == cur) { strcpy(p.why, "Already maxed"); return p; }
        p.out = p.in;
        p.out.ench = enchMake(enchId((unsigned char)be), nl);
        p.cost = 2 + 2 * nl;
        p.ok = true;
        strcpy(p.why, "Combine tool and book");
    }
    return p;
}

void anvilOpen() {
    g_anvilOpen = true;
    s_msg[0] = 0;
    Inventory* inv = g_level.player->inventory;
    ItemInstance* sel = inv->getSelected();
    s_mode = 0;
    if (sel && !sel->isNull()) {
        if (sel->id == ITEM_NAME_TAG) s_mode = 0;
        else if (sel->id == ITEM_BOOK) s_mode = 1;
        else s_mode = 2;
    }
    soundPlay("random.click", 1.0f, 1.0f);
}

static bool afford(int cost) { return creative() || xpLevel() >= cost; }

static void confirm() {
    Plan p = makePlan();
    if (!p.ok) { snprintf(s_msg, sizeof s_msg, "%s", p.why); return; }
    if (!afford(p.cost)) { snprintf(s_msg, sizeof s_msg, "Not enough levels"); return; }
    Inventory* inv = g_level.player->inventory;
    ItemInstance* sel = inv->getSelected();
    if (!sel) return;

    if (s_mode == 0) {
        const char* cur = nameTagGet(sel->data);
        startOsk(OSK_TARGET_ANVIL, "Name tag:", cur ? cur : "", NAMETAG_LEN - 1);
        return;                       // level is spent when the name is entered
    }
    if (!creative()) xpSpendLevels(p.cost);

    ItemInstance made = p.out;
    if (s_mode == 1) {
        int r = rand() % 100;
        int lvl = r < 50 ? 1 : (r < 85 ? 2 : 3);
        int id = 1 + rand() % 3;
        made.data = enchMake(id, lvl);
    }
    if (sel->count > 1) {
        sel->count--;
        if (!inv->add(made)) g_level.player->drop(new ItemInstance(made));
    } else {
        *sel = made;
    }
    if (s_mode == 2 && p.bookSlot >= 0) {
        ItemInstance* b = inv->getItem(p.bookSlot);
        if (b) b->setNull();
    }
    char t[40];
    unsigned char e = (s_mode == 1) ? (unsigned char)made.data : made.ench;
    enchText(e, t, sizeof t);
    snprintf(s_msg, sizeof s_msg, "%s!", t);
    soundPlay("random.click", 1.0f, 1.0f);
    achOnAnvil();
}

struct AnvilScreen : Screen {
    void renderBackground(MenuState& s) { Screen::renderBackground(s); }
    void renderContent(MenuState& s);
    void handleInput(MenuState& s, unsigned int pressed, unsigned int held);
};

void AnvilScreen::handleInput(MenuState&, unsigned int pressed, unsigned int) {
    if (!g_level.player || g_level.player->hurtTime > 0) { g_anvilOpen = false; return; }
    if (pressed & PSP_CTRL_CIRCLE) { g_anvilOpen = false; soundPlay("random.click", 1.0f, 1.0f); return; }
    if (pressed & (PSP_CTRL_LTRIGGER | PSP_CTRL_LEFT))  { s_mode = (s_mode + 2) % 3; s_msg[0] = 0; soundPlay("random.click", 1.0f, 1.0f); }
    if (pressed & (PSP_CTRL_RTRIGGER | PSP_CTRL_RIGHT)) { s_mode = (s_mode + 1) % 3; s_msg[0] = 0; soundPlay("random.click", 1.0f, 1.0f); }
    if (pressed & PSP_CTRL_CROSS) confirm();
}

static void box(float x, float y, float w, float h, unsigned fill, unsigned edge) {
    drawRect(x, y, w, h, edge);
    drawRect(x + 1.0f, y + 1.0f, w - 2.0f, h - 2.0f, fill);
}

static void slot(MenuState& s, float x, float y, const ItemInstance& it, int dataOverride) {
    box(x, y, 36.0f, 36.0f, 0xFF3A3A3Au, 0xFF101010u);
    if (!it.isNull()) {
        int d = dataOverride >= 0 ? dataOverride : it.data;
        drawBlockIcon(it.id, (unsigned char)d, x + 4.0f, y + 4.0f, 28.0f);
    }
}

void AnvilScreen::renderContent(MenuState& s) {
    if (!s.haveFont || !g_level.player) return;
    sceGuDisable(GU_DEPTH_TEST);
    const float PX = 60.0f, PY = 24.0f, PW = 360.0f, PH = 224.0f;
    box(PX, PY, PW, PH, 0xF0202020u, 0xFF909090u);

    const char* title = "Anvil";
    float tw = fontTextWidth(&s.font, title) * 1.5f;
    fontDrawTextShadow(&s.font, 240.0f - tw * 0.5f, PY + 8.0f, title, 0xFFFFFFFFu, 1.5f);

    char lv[24]; snprintf(lv, sizeof lv, "Level %d", xpLevel());
    fontDrawTextShadow(&s.font, PX + PW - 12.0f - fontTextWidth(&s.font, lv), PY + 10.0f, lv, 0xFF80FF20u, 1.0f);

    // mode tabs
    for (int i = 0; i < 3; i++) {
        float x = PX + 16.0f + i * 112.0f;
        bool a = (i == s_mode);
        box(x, PY + 34.0f, 106.0f, 20.0f, a ? 0xFF505050u : 0xFF2C2C2Cu, a ? 0xFFE0E0E0u : 0xFF505050u);
        float w = fontTextWidth(&s.font, kModes[i]);
        fontDrawTextShadow(&s.font, x + (106.0f - w) * 0.5f, PY + 40.0f, kModes[i],
                           a ? 0xFFFFFFFFu : 0xFFA0A0A0u, 1.0f);
    }

    Plan p = makePlan();
    const float SY = PY + 74.0f;
    slot(s, PX + 40.0f, SY, p.in, -1);
    fontDrawTextShadow(&s.font, PX + 84.0f, SY + 12.0f, "+", 0xFFFFFFFFu, 1.5f);
    slot(s, PX + 108.0f, SY, p.book, -1);
    fontDrawTextShadow(&s.font, PX + 154.0f, SY + 12.0f, "=", 0xFFFFFFFFu, 1.5f);
    ItemInstance outShow = p.out;
    int od = -1;
    if (s_mode == 1) { outShow = ItemInstance(ITEM_ENCHANTED_BOOK, 1, 0); od = 0; }
    slot(s, PX + 180.0f, SY, p.ok ? outShow : ItemInstance(), od);
    if (s_mode == 1)
        fontDrawTextShadow(&s.font, PX + 190.0f, SY + 12.0f, "?", 0xFFE0E0E0u, 1.5f);

    // description / result text
    float ty = SY + 46.0f;
    fontDrawTextShadow(&s.font, PX + 16.0f, ty, p.why, p.ok ? 0xFFE0E0E0u : 0xFFFF7070u, 1.0f);
    if (p.ok && s_mode == 2) {
        char t[48]; enchText(p.out.ench, t, sizeof t);
        fontDrawTextShadow(&s.font, PX + 16.0f, ty + 14.0f, t, 0xFFA0A0FFu, 1.0f);
    }
    if (p.ok) {
        char c[48];
        if (creative()) snprintf(c, sizeof c, "Cost: free (creative)");
        else snprintf(c, sizeof c, "Cost: %d level%s", p.cost, p.cost == 1 ? "" : "s");
        fontDrawTextShadow(&s.font, PX + 16.0f, ty + 28.0f, c,
                           afford(p.cost) ? 0xFF80FF20u : 0xFFFF5050u, 1.0f);
    }
    if (s_msg[0])
        fontDrawTextShadow(&s.font, PX + 16.0f, ty + 44.0f, s_msg, 0xFFFFD060u, 1.0f);

    fontDrawTextShadow(&s.font, PX + 12.0f, PY + PH - 16.0f,
                       "L/R: mode    X: confirm    O: close", 0xFF909090u, 1.0f);
    sceGuEnable(GU_DEPTH_TEST);
}

static AnvilScreen s_anvilScreen;
Screen& anvilScreen() { return s_anvilScreen; }
