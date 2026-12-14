// Anvil and Enchanting Table screens, after Minecraft 1.12.2 (ContainerRepair / ContainerEnchantment).
#include "client/gui/screens/screen.h"
#include "client/gui/hud.h"
#include "client/gamemode/gamemode.h"
#include "client/achievements/achievements.h"
#include "world/level/level.h"
#include "world/level/world.h"
#include "world/level/chunk/chunk.h"
#include "world/entity/local_player.h"
#include "world/inventory/inventory.h"
#include "world/item/item.h"
#include "world/item/item_instance.h"
#include "world/enchant/enchant.h"
#include "world/nametag/nametag.h"
#include "world/xp/xp.h"
#include "world/level/levelgen/Random.h"
#include "platform/audio/sound.h"
#include "gpu/font.h"
#include "gpu/gu.h"
#include <pspgu.h>
#include <pspctrl.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

extern World g_world;
bool g_anvilOpen = false;

static int  s_mode = 0;                 // 0 anvil, 1 enchanting table
static ItemInstance s_slot[2];          // anvil: left, right   table: item, lapis
static ItemInstance s_out;              // anvil output
static int  s_cost = 0, s_mat = 0;      // anvil level cost, material units used
static bool s_tooExp = false, s_valid = false, s_renamed = false;
static char s_name[NAMETAG_LEN + 1] = "";
static bool s_nameSet = false;
static int  s_ax, s_ay, s_az;           // block position
static int  s_power = 0;                // bookshelves around a table
static int  s_lv[3];                    // table level requirements
static unsigned int s_clue[3];
static unsigned int s_seed = 12345;
static int  s_focus = 0;                // 0 inventory list, 1 slots/options
static int  s_sel = 0;                  // target in slots row
static int  s_cursor = 0;
static std::vector<int> s_list;
static char s_msg[64] = "";

static bool creative() { return g_gameMode && g_gameMode->isCreative(); }
static int  nTargets() { return s_mode == 0 ? 3 : 5; }

// ---------------------------------------------------------------- helpers
static bool isLapis(const ItemInstance& it) { return !it.isNull() && it.id == ITEM_BONEMEAL && it.data == 4; }

static int maxDmg(const ItemInstance& it) {
    Item* i = it.getItem();
    return i ? i->maxDamage : 0;
}

static void giveBack(ItemInstance& it) {
    if (it.isNull()) return;
    ItemInstance c(it);
    if (!g_level.player->inventory->add(c)) g_level.player->drop(new ItemInstance(c));
    it.setNull();
}

static void rebuildList() {
    s_list.clear();
    Inventory* inv = g_level.player->inventory;
    for (int i = inv->firstGridSlot(); i < inv->getContainerSize(); i++) {
        ItemInstance* it = inv->getItem(i);
        if (it && !it->isNull()) s_list.push_back(i);
    }
    if (s_cursor >= (int)s_list.size()) s_cursor = (int)s_list.size() - 1;
    if (s_cursor < 0) s_cursor = 0;
}

// ---------------------------------------------------------------- table
static int countPower() {
    int n = 0;
    for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) {
        if (dx == 0 && dz == 0) continue;
        if (worldBlock(&g_world, s_ax + dx, s_ay,     s_az + dz) != 0) continue;
        if (worldBlock(&g_world, s_ax + dx, s_ay + 1, s_az + dz) != 0) continue;
        for (int dy = 0; dy <= 1; dy++) {
            if (worldBlock(&g_world, s_ax + dx * 2, s_ay + dy, s_az + dz * 2) == BLOCK_BOOKSHELF) n++;
            if (dx != 0 && dz != 0) {
                if (worldBlock(&g_world, s_ax + dx * 2, s_ay + dy, s_az + dz) == BLOCK_BOOKSHELF) n++;
                if (worldBlock(&g_world, s_ax + dx, s_ay + dy, s_az + dz * 2) == BLOCK_BOOKSHELF) n++;
            }
        }
    }
    return n > 15 ? 15 : n;
}

static int calcLevel(Random& r, int slot, int power) {
    if (power > 15) power = 15;
    int base = r.nextInt(8) + 1 + (power >> 1) + r.nextInt(power + 1);
    if (slot == 0) return base / 3 > 1 ? base / 3 : 1;
    if (slot == 1) return base * 2 / 3 + 1;
    return base > power * 2 ? base : power * 2;
}

static void recomputeTable() {
    s_power = countPower();
    for (int i = 0; i < 3; i++) { s_lv[i] = 0; s_clue[i] = 0; }
    if (!isEnchantableForTable(s_slot[0])) return;
    Random r((long)s_seed);
    for (int i = 0; i < 3; i++) {
        s_lv[i] = calcLevel(r, i, s_power);
        if (s_lv[i] < i + 1) s_lv[i] = 0;
    }
    for (int i = 0; i < 3; i++) {
        if (s_lv[i] <= 0) continue;
        Random r2((long)(s_seed + i));
        s_clue[i] = enchBuildList(r2, s_slot[0].id, s_lv[i]);
    }
}

static void doEnchant(int i) {
    if (!isEnchantableForTable(s_slot[0]) || s_lv[i] <= 0) return;
    if (!creative()) {
        if (!isLapis(s_slot[1]) || s_slot[1].count < i + 1) { snprintf(s_msg, sizeof s_msg, "Need %d lapis lazuli", i + 1); return; }
        if (xpLevel() < s_lv[i]) { snprintf(s_msg, sizeof s_msg, "Need level %d", s_lv[i]); return; }
    }
    Random r((long)(s_seed + i));
    unsigned int list = enchBuildList(r, s_slot[0].id, s_lv[i]);
    if (!list) return;
    if (s_slot[0].id == ITEM_BOOK) s_slot[0].id = ITEM_ENCHANTED_BOOK;
    s_slot[0].ench = list;
    if (!creative()) {
        s_slot[1].count -= i + 1;
        if (s_slot[1].count <= 0) s_slot[1].setNull();
        xpSpendLevels(i + 1);
    }
    s_seed = (unsigned int)rand();
    snprintf(s_msg, sizeof s_msg, "Enchanted!");
    soundPlay("random.click", 1.0f, 1.0f);
    achOnAnvil();
    recomputeTable();
}

// ---------------------------------------------------------------- anvil
static void computeAnvil() {
    s_out.setNull(); s_cost = 0; s_mat = 0; s_tooExp = false; s_valid = false; s_renamed = false;
    ItemInstance& L = s_slot[0];
    ItemInstance& R = s_slot[1];
    if (L.isNull()) return;

    ItemInstance copy(L);
    int i = 0, prior = L.repairCost + (R.isNull() ? 0 : R.repairCost), renameCost = 0, mat = 0;

    if (!R.isNull()) {
        bool rBook = (R.id == ITEM_ENCHANTED_BOOK && R.ench);
        int md = maxDmg(copy);
        bool durable = md > 0;
        if (durable && repairsWith(copy.id, R)) {
            int rep = copy.data < md / 4 ? copy.data : md / 4;
            if (rep <= 0) return;
            int n;
            for (n = 0; rep > 0 && n < R.count; n++) {
                copy.data -= rep; i++;
                rep = copy.data < md / 4 ? copy.data : md / 4;
            }
            mat = n;
        } else {
            if (!rBook && (copy.id != R.id || !durable)) return;
            if (durable && !rBook) {
                int l = md - L.data, i1 = md - R.data;
                int j1 = i1 + md * 12 / 100;
                int l1 = md - (l + j1);
                if (l1 < 0) l1 = 0;
                if (l1 < copy.data) { copy.data = l1; i += 2; }
            }
            bool any = false, bad = false;
            for (int k = 0; k < 4; k++) {
                int e, rl;
                if (!enchAt(R.ench, k, &e, &rl)) continue;
                int cur = enchGet(copy.ench, e);
                int nl = (cur == rl) ? rl + 1 : (rl > cur ? rl : cur);
                bool ok = (copy.id == ITEM_ENCHANTED_BOOK) || creative() || enchApplies(e, copy.id);
                for (int q = 0; q < 4; q++) {
                    int e1, l1;
                    if (!enchAt(copy.ench, q, &e1, &l1)) continue;
                    if (e1 != e && enchConflicts(e, e1)) { ok = false; i++; }
                }
                if (!ok) { bad = true; continue; }
                any = true;
                if (nl > enchMaxLevel(e)) nl = enchMaxLevel(e);
                copy.ench = enchPut(copy.ench, e, nl);
                int mult = enchAnvilMultiplier(e);
                if (rBook) { mult /= 2; if (mult < 1) mult = 1; }
                i += mult * nl;
                if (L.count > 1) i = 40;
            }
            if (bad && !any) return;
        }
    }

    if (s_nameSet && L.id == ITEM_NAME_TAG && s_name[0]) {
        const char* cur = nameTagGet(L.data);
        if (!cur || strcmp(cur, s_name) != 0) { renameCost = 1; i += 1; s_renamed = true; }
    }
    int total = prior + i;
    if (i <= 0) return;
    if (renameCost == i && renameCost > 0 && total >= 40) total = 39;
    if (total >= 40 && !creative()) { s_tooExp = true; s_cost = total; return; }

    int rc = copy.repairCost;
    if (!R.isNull() && rc < R.repairCost) rc = R.repairCost;
    if (renameCost != i || renameCost == 0) rc = rc * 2 + 1;
    if (rc > 255) rc = 255;
    copy.repairCost = (unsigned char)rc;
    s_out = copy; s_cost = total < 1 ? 1 : total; s_mat = mat; s_valid = true;
}

static void damageAnvil() {
    if (rand() % 100 >= 12) return;
    int data = worldData(&g_world, s_ax, s_ay, s_az);
    int dmg = ((data >> 2) & 3) + 1;
    if (dmg > 2) {
        worldSetBlockAndData(&g_world, s_ax, s_ay, s_az, BLOCK_AIR, 0);
        worldRebuildAroundNow(&g_world, s_ax, s_ay, s_az);
        soundPlay("random.click", 1.0f, 0.6f);
        g_anvilOpen = false;
        return;
    }
    worldSetBlockAndData(&g_world, s_ax, s_ay, s_az, BLOCK_ANVIL, (unsigned char)((data & 3) | (dmg << 2)));
}

static void takeOutput() {
    if (!s_valid) { snprintf(s_msg, sizeof s_msg, s_tooExp ? "Too Expensive!" : "Nothing to do"); return; }
    if (!creative() && xpLevel() < s_cost) { snprintf(s_msg, sizeof s_msg, "Need level %d", s_cost); return; }
    ItemInstance out(s_out);
    if (s_renamed) { short d = nameTagAdd(s_name); if (d) out.data = d; }
    if (!creative()) xpSpendLevels(s_cost);
    s_slot[0].setNull();
    if (s_mat > 0) { s_slot[1].count -= s_mat; if (s_slot[1].count <= 0) s_slot[1].setNull(); }
    else s_slot[1].setNull();
    if (!g_level.player->inventory->add(out)) g_level.player->drop(new ItemInstance(out));
    s_nameSet = false;
    soundPlay("random.click", 1.0f, 1.0f);
    achOnAnvil();
    damageAnvil();
    rebuildList();
    computeAnvil();
}

// ---------------------------------------------------------------- shared
static void recompute() {
    s_msg[0] = 0;
    if (s_mode == 0) computeAnvil(); else recomputeTable();
}

static bool slotAccepts(int slot, const ItemInstance& it) {
    if (s_mode == 1) return slot == 1 ? isLapis(it) : (slot == 0 && (isEnchantableForTable(it)));
    return slot == 0 || slot == 1;
}

static void moveToSlot(int invSlot) {
    ItemInstance* src = g_level.player->inventory->getItem(invSlot);
    if (!src || src->isNull()) return;
    int slot = (s_sel < 2) ? s_sel : 0;
    if (!slotAccepts(slot, *src)) {
        int other = 1 - slot;
        if (s_sel >= 2 || !slotAccepts(slot, *src)) { if (slotAccepts(other, *src)) slot = other; else { snprintf(s_msg, sizeof s_msg, "Doesn't fit here"); return; } }
    }
    if (s_mode == 0 && s_sel >= 2) slot = s_slot[0].isNull() ? 0 : 1;
    ItemInstance& dst = s_slot[slot];
    int n = (s_mode == 1 && slot == 0) ? 1 : src->count;
    if (!dst.isNull() && !(dst.id == src->id && dst.data == src->data && dst.ench == src->ench && dst.repairCost == src->repairCost)) giveBack(dst);
    if (dst.isNull()) { dst = *src; dst.count = n; }
    else { int sp = dst.getMaxStackSize() - dst.count; if (n > sp) n = sp; dst.count += n; }
    src->count -= n;
    if (src->count <= 0) g_level.player->inventory->clearSlot(invSlot);
    soundPlay("random.click", 1.0f, 1.0f);
    rebuildList();
    recompute();
}

static void closeAll() {
    giveBack(s_slot[0]); giveBack(s_slot[1]);
    s_out.setNull();
    g_anvilOpen = false;
}

static void openCommon(int mode) {
    s_mode = mode; s_slot[0].setNull(); s_slot[1].setNull(); s_out.setNull();
    s_focus = 0; s_sel = 0; s_cursor = 0; s_msg[0] = 0; s_nameSet = false; s_name[0] = 0;
    rebuildList();
    recompute();
    g_anvilOpen = true;
    soundPlay("random.click", 1.0f, 1.0f);
}

void anvilOpen(int x, int y, int z) { s_ax = x; s_ay = y; s_az = z; openCommon(0); }
void enchantTableOpen(int x, int y, int z) { s_ax = x; s_ay = y; s_az = z; if (s_seed == 12345) s_seed = (unsigned)rand(); openCommon(1); }

void anvilSetName(const char* n) {
    snprintf(s_name, sizeof s_name, "%s", n ? n : "");
    s_nameSet = s_name[0] != 0;
    recompute();
}

// ---------------------------------------------------------------- screen
struct AnvilScreen : Screen {
    void renderBackground(MenuState& s) { Screen::renderBackground(s); }
    void renderContent(MenuState& s);
    void handleInput(MenuState& s, unsigned int pressed, unsigned int held);
};

void AnvilScreen::handleInput(MenuState&, unsigned int pressed, unsigned int) {
    if (!g_level.player) { g_anvilOpen = false; return; }
    if (pressed & PSP_CTRL_CIRCLE) { closeAll(); soundPlay("random.click", 1.0f, 1.0f); return; }
    if (pressed & PSP_CTRL_TRIANGLE) { s_focus ^= 1; soundPlay("random.click", 1.0f, 1.0f); }

    if (s_focus == 0) {
        if ((pressed & PSP_CTRL_UP) && s_cursor > 0) s_cursor--;
        if ((pressed & PSP_CTRL_DOWN) && s_cursor + 1 < (int)s_list.size()) s_cursor++;
        if ((pressed & PSP_CTRL_LTRIGGER)) { s_cursor -= 5; if (s_cursor < 0) s_cursor = 0; }
        if ((pressed & PSP_CTRL_RTRIGGER)) { s_cursor += 5; if (s_cursor >= (int)s_list.size()) s_cursor = (int)s_list.size() - 1; if (s_cursor < 0) s_cursor = 0; }
        if ((pressed & PSP_CTRL_CROSS) && !s_list.empty()) moveToSlot(s_list[s_cursor]);
    } else {
        int nt = nTargets();
        if (pressed & PSP_CTRL_LEFT)  s_sel = (s_sel + nt - 1) % nt;
        if (pressed & PSP_CTRL_RIGHT) s_sel = (s_sel + 1) % nt;
        if (s_mode == 1) { if (pressed & PSP_CTRL_UP) s_sel = s_sel >= 2 ? (s_sel > 2 ? s_sel - 1 : 0) : s_sel;
                           if (pressed & PSP_CTRL_DOWN) s_sel = s_sel < 2 ? 2 : (s_sel < 4 ? s_sel + 1 : s_sel); }
        if (pressed & PSP_CTRL_CROSS) {
            if (s_mode == 0) {
                if (s_sel == 2) takeOutput();
                else if (!s_slot[s_sel].isNull()) { giveBack(s_slot[s_sel]); rebuildList(); recompute(); soundPlay("random.click", 1.0f, 1.0f); }
            } else {
                if (s_sel < 2) { if (!s_slot[s_sel].isNull()) { giveBack(s_slot[s_sel]); rebuildList(); recompute(); soundPlay("random.click", 1.0f, 1.0f); } }
                else { doEnchant(s_sel - 2); rebuildList(); }
            }
        }
    }
    if (s_mode == 0 && (pressed & PSP_CTRL_SQUARE)) {
        if (!s_slot[0].isNull() && s_slot[0].id == ITEM_NAME_TAG) {
            const char* cur = nameTagGet(s_slot[0].data);
            startOsk(OSK_TARGET_ANVIL, "Name tag:", s_name[0] ? s_name : (cur ? cur : ""), NAMETAG_LEN - 1);
        } else snprintf(s_msg, sizeof s_msg, "Only name tags can be renamed");
    }
}

static void box(float x, float y, float w, float h, unsigned fill, unsigned edge) {
    drawRect(x, y, w, h, edge);
    drawRect(x + 1.0f, y + 1.0f, w - 2.0f, h - 2.0f, fill);
}

static void slotBox(MenuState& s, float x, float y, const ItemInstance& it, bool sel) {
    box(x, y, 28.0f, 28.0f, 0xFF3A3A3Au, sel ? 0xFFFFE060u : 0xFF101010u);
    if (it.isNull()) return;
    drawBlockIcon(it.id, (unsigned char)(it.id == ITEM_ENCHANTED_BOOK ? 0 : it.data), x + 4.0f, y + 4.0f, 20.0f);
    if (it.ench) drawRect(x + 1.0f, y + 1.0f, 26.0f, 2.0f, 0xFFB060FFu);
    if (it.count > 1) { char c[8]; snprintf(c, sizeof c, "%d", it.count); fontDrawTextShadow(&s.font, x + 16.0f, y + 18.0f, c, 0xFFFFFFFFu, 1.0f); }
}

static float drawEnchLines(MenuState& s, float x, float y, unsigned int packed) {
    for (int k = 0; k < 4; k++) {
        int e, l; if (!enchAt(packed, k, &e, &l)) continue;
        char t[40]; enchText(e, l, t, sizeof t);
        fontDrawTextShadow(&s.font, x, y, t, 0xFFB8A0FFu, 1.0f); y += 11.0f;
    }
    return y;
}

void AnvilScreen::renderContent(MenuState& s) {
    if (!s.haveFont || !g_level.player) return;
    sceGuDisable(GU_DEPTH_TEST);
    const float PX = 30.0f, PY = 8.0f, PW = 420.0f, PH = 256.0f;
    box(PX, PY, PW, PH, 0xF0202020u, 0xFF909090u);
    fontDrawTextShadow(&s.font, PX + 10.0f, PY + 8.0f, s_mode == 0 ? "Repair & Name" : "Enchant", 0xFFFFFFFFu, 1.5f);
    char lv[24]; snprintf(lv, sizeof lv, "Level %d", xpLevel());
    fontDrawTextShadow(&s.font, PX + PW - 10.0f - fontTextWidth(&s.font, lv), PY + 10.0f, lv, 0xFF80FF20u, 1.0f);

    const float SY = PY + 34.0f;
    if (s_mode == 0) {
        slotBox(s, PX + 20.0f, SY, s_slot[0], s_focus == 1 && s_sel == 0);
        fontDrawTextShadow(&s.font, PX + 54.0f, SY + 8.0f, "+", 0xFFFFFFFFu, 1.5f);
        slotBox(s, PX + 70.0f, SY, s_slot[1], s_focus == 1 && s_sel == 1);
        fontDrawTextShadow(&s.font, PX + 104.0f, SY + 8.0f, "=", 0xFFFFFFFFu, 1.5f);
        slotBox(s, PX + 120.0f, SY, s_valid ? s_out : ItemInstance(), s_focus == 1 && s_sel == 2);
        if (s_valid && s_renamed) {
            char nb[40]; snprintf(nb, sizeof nb, "-> %s", s_name);
            fontDrawTextShadow(&s.font, PX + 160.0f, SY + 2.0f, nb, 0xFFFFFFFFu, 1.0f);
        }
        float ty = SY + 36.0f;
        if (s_tooExp) fontDrawTextShadow(&s.font, PX + 20.0f, ty, "Too Expensive!", 0xFFFF4040u, 1.0f);
        else if (s_valid) {
            char c[48]; snprintf(c, sizeof c, "Enchantment Cost: %d", s_cost);
            bool ok = creative() || xpLevel() >= s_cost;
            fontDrawTextShadow(&s.font, PX + 20.0f, ty, c, ok ? 0xFF80FF20u : 0xFFFF5050u, 1.0f);
            if (s_out.ench) drawEnchLines(s, PX + 20.0f, ty + 12.0f, s_out.ench);
        }
        if (!s_slot[0].isNull() && s_slot[0].id == ITEM_NAME_TAG)
            fontDrawTextShadow(&s.font, PX + 190.0f, SY + 36.0f, "Square: rename tag", 0xFFA0A0A0u, 1.0f);
    } else {
        slotBox(s, PX + 20.0f, SY, s_slot[0], s_focus == 1 && s_sel == 0);
        slotBox(s, PX + 20.0f, SY + 36.0f, s_slot[1], s_focus == 1 && s_sel == 1);
        for (int i = 0; i < 3; i++) {
            float y = SY + i * 26.0f - 4.0f;
            bool on = s_lv[i] > 0;
            bool afford = on && (creative() || (isLapis(s_slot[1]) && s_slot[1].count >= i + 1 && xpLevel() >= s_lv[i]));
            bool sel = (s_focus == 1 && s_sel == 2 + i);
            box(PX + 70.0f, y, 330.0f, 22.0f, afford ? 0xFF3A3050u : 0xFF282828u, sel ? 0xFFFFE060u : (afford ? 0xFF8070B0u : 0xFF484848u));
            if (on) {
                char a[24]; snprintf(a, sizeof a, "%d", s_lv[i]);
                fontDrawTextShadow(&s.font, PX + 78.0f, y + 7.0f, a, afford ? 0xFF80FF20u : 0xFFFF6060u, 1.0f);
                char clue[48] = "";
                int e, l;
                if (enchAt(s_clue[i], 0, &e, &l)) snprintf(clue, sizeof clue, "%s...?", enchName(e));
                fontDrawTextShadow(&s.font, PX + 104.0f, y + 7.0f, clue, 0xFFE0D0FFu, 1.0f);
                char lp[24]; snprintf(lp, sizeof lp, "%d lapis", i + 1);
                fontDrawTextShadow(&s.font, PX + 400.0f - 8.0f - fontTextWidth(&s.font, lp), y + 7.0f, lp, 0xFF9090FFu, 1.0f);
            }
        }
        char pw[40]; snprintf(pw, sizeof pw, "Bookshelf power: %d", s_power);
        fontDrawTextShadow(&s.font, PX + 70.0f, SY + 78.0f - 4.0f, pw, 0xFF909090u, 1.0f);
    }
    if (s_msg[0]) fontDrawTextShadow(&s.font, PX + 240.0f, PY + 10.0f - 0.0f, "", 0, 1.0f);
    if (s_msg[0]) fontDrawTextShadow(&s.font, PX + 20.0f, PY + PH - 26.0f, s_msg, 0xFFFFD060u, 1.0f);

    // inventory list
    const float LY = PY + 124.0f;
    box(PX + 10.0f, LY - 4.0f, 250.0f, 104.0f, 0xFF181818u, 0xFF505050u);
    int rows = 6, first = s_cursor - rows + 1; if (first < 0) first = 0;
    if (s_cursor < first) first = s_cursor;
    for (int r = 0; r < rows; r++) {
        int idx = first + r;
        if (idx >= (int)s_list.size()) break;
        ItemInstance* it = g_level.player->inventory->getItem(s_list[idx]);
        if (!it || it->isNull()) continue;
        float y = LY + r * 16.0f;
        if (idx == s_cursor) drawRect(PX + 12.0f, y - 1.0f, 246.0f, 16.0f, s_focus == 0 ? 0xFF505030u : 0xFF303030u);
        drawBlockIcon(it->id, (unsigned char)(it->id == ITEM_ENCHANTED_BOOK ? 0 : it->data), PX + 14.0f, y - 1.0f, 14.0f);
        char nm[48]; snprintf(nm, sizeof nm, "%s", getBlockName(it->id, (unsigned char)it->data));
        fontDrawTextShadow(&s.font, PX + 32.0f, y + 2.0f, nm, it->ench ? 0xFFC8B0FFu : 0xFFFFFFFFu, 1.0f);
        if (it->count > 1) { char c[8]; snprintf(c, sizeof c, "x%d", it->count); fontDrawTextShadow(&s.font, PX + 236.0f, y + 2.0f, c, 0xFFB0B0B0u, 1.0f); }
    }
    if (s_list.empty()) fontDrawTextShadow(&s.font, PX + 20.0f, LY + 6.0f, "Inventory is empty", 0xFF808080u, 1.0f);

    // details of highlighted inventory item
    if (!s_list.empty()) {
        ItemInstance* it = g_level.player->inventory->getItem(s_list[s_cursor]);
        if (it && !it->isNull()) {
            float dx = PX + 270.0f, dy = LY;
            fontDrawTextShadow(&s.font, dx, dy, getBlockName(it->id, (unsigned char)it->data), 0xFFFFFFFFu, 1.0f);
            dy += 12.0f;
            int md = maxDmg(*it);
            if (md > 0) { char d[40]; snprintf(d, sizeof d, "Durability %d/%d", md - it->data, md); fontDrawTextShadow(&s.font, dx, dy, d, 0xFFB0B0B0u, 1.0f); dy += 11.0f; }
            dy = drawEnchLines(s, dx, dy, it->ench);
            if (it->repairCost) { char d[32]; snprintf(d, sizeof d, "Work penalty: %d", it->repairCost); fontDrawTextShadow(&s.font, dx, dy, d, 0xFF909090u, 1.0f); }
        }
    }
    fontDrawTextShadow(&s.font, PX + 10.0f, PY + PH - 14.0f,
        s_mode == 0 ? "X: put/take  Tri: switch  Sq: rename  O: close" : "X: put/take/enchant  Tri: switch  O: close",
        0xFF909090u, 1.0f);
    sceGuEnable(GU_DEPTH_TEST);
}

static AnvilScreen s_anvilScreen;
Screen& anvilScreen() { return s_anvilScreen; }
