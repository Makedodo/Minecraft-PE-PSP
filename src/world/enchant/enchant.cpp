#include "world/enchant/enchant.h"
#include "world/item/item.h"
#include "world/level/chunk/chunk.h"
#include <cstdio>
#include <cmath>

static const char* kNames[E_COUNT] = {
    "Protection", "Feather Falling", "Sharpness", "Smite", "Bane of Arthropods",
    "Knockback", "Fire Aspect", "Efficiency", "Silk Touch", "Unbreaking", "Fortune", "Power"
};
static const unsigned char kMax[E_COUNT]    = { 4, 4, 5, 5, 5, 2, 2, 5, 1, 3, 3, 5 };
static const unsigned char kWeight[E_COUNT] = { 10, 5, 10, 5, 5, 5, 2, 10, 1, 5, 2, 10 };

const char* enchName(int e) { return (e >= 0 && e < E_COUNT) ? kNames[e] : ""; }
int enchMaxLevel(int e) { return kMax[e]; }
int enchWeight(int e) { return kWeight[e]; }
int enchAnvilMultiplier(int e) {
    int w = kWeight[e];
    return w >= 10 ? 1 : (w >= 5 ? 2 : (w >= 2 ? 4 : 8));
}

void enchText(int e, int lvl, char* out, int cap) {
    static const char* rn[] = { "", " I", " II", " III", " IV", " V" };
    if (lvl > 5) lvl = 5;
    if (kMax[e] == 1) snprintf(out, cap, "%s", kNames[e]);
    else snprintf(out, cap, "%s%s", kNames[e], rn[lvl]);
}

int enchGet(unsigned int p, int e) {
    for (int i = 0; i < 4; i++) {
        unsigned b = (p >> (i * 8)) & 0xFF;
        if ((int)(b >> 4) == e + 1) return b & 15;
    }
    return 0;
}

unsigned int enchPut(unsigned int p, int e, int lvl) {
    for (int i = 0; i < 4; i++) {
        unsigned b = (p >> (i * 8)) & 0xFF;
        if ((int)(b >> 4) == e + 1) {
            p &= ~(0xFFu << (i * 8));
            if (lvl > 0) p |= ((unsigned)((e + 1) << 4 | (lvl & 15))) << (i * 8);
            return p;
        }
    }
    if (lvl <= 0) return p;
    for (int i = 0; i < 4; i++)
        if (((p >> (i * 8)) & 0xFF) == 0) return p | (((unsigned)((e + 1) << 4 | (lvl & 15))) << (i * 8));
    return p;
}

int enchCount(unsigned int p) {
    int n = 0;
    for (int i = 0; i < 4; i++) if ((p >> (i * 8)) & 0xFF) n++;
    return n;
}

bool enchAt(unsigned int p, int idx, int* e, int* lvl) {
    int n = 0;
    for (int i = 0; i < 4; i++) {
        unsigned b = (p >> (i * 8)) & 0xFF;
        if (!b) continue;
        if (n++ == idx) { *e = (int)(b >> 4) - 1; *lvl = b & 15; return true; }
    }
    return false;
}

int enchMinPower(int e, int l) {
    switch (e) {
        case E_PROTECTION:    return 1 + (l - 1) * 11;
        case E_FEATHER_FALLING: return 5 + (l - 1) * 6;
        case E_SHARPNESS:     return 1 + (l - 1) * 11;
        case E_SMITE: case E_BANE: return 5 + (l - 1) * 8;
        case E_KNOCKBACK:     return 5 + (l - 1) * 20;
        case E_FIRE_ASPECT:   return 10 + (l - 1) * 20;
        case E_EFFICIENCY:    return 1 + (l - 1) * 10;
        case E_SILK_TOUCH:    return 15;
        case E_UNBREAKING:    return 5 + (l - 1) * 8;
        case E_FORTUNE:       return 15 + (l - 1) * 9;
        case E_POWER:         return 1 + (l - 1) * 10;
    }
    return 1;
}

int enchMaxPower(int e, int l) {
    int m = enchMinPower(e, l);
    switch (e) {
        case E_PROTECTION:      return m + 11;
        case E_FEATHER_FALLING: return m + 6;
        case E_SHARPNESS:       return m + 20;
        case E_SMITE: case E_BANE: return m + 20;
        case E_KNOCKBACK:       return m + 50;
        case E_FIRE_ASPECT:     return m + 50;
        case E_EFFICIENCY:      return m + 50;
        case E_SILK_TOUCH:      return m + 50;
        case E_UNBREAKING:      return m + 50;
        case E_FORTUNE:         return m + 50;
        case E_POWER:           return m + 15;
    }
    return m + 10;
}

bool enchConflicts(int a, int b) {
    if (a == b) return false;
    auto dmg = [](int x) { return x == E_SHARPNESS || x == E_SMITE || x == E_BANE; };
    if (dmg(a) && dmg(b)) return true;
    if ((a == E_SILK_TOUCH && b == E_FORTUNE) || (a == E_FORTUNE && b == E_SILK_TOUCH)) return true;
    return false;
}

// materials: 0 wood, 1 stone, 2 iron, 3 diamond, 4 gold
static int toolMat(int id) {
    switch (id) {
        case 268: case 269: case 270: case 271: case 290: return 0;
        case 272: case 273: case 274: case 275: case 291: return 1;
        case 267: case 256: case 257: case 258: case 292: return 2;
        case 276: case 277: case 278: case 279: case 293: return 3;
        case 283: case 284: case 285: case 286: case 294: return 4;
    }
    return -1;
}

int toolKind(int id) {
    switch (id) {
        case 267: case 268: case 272: case 276: case 283: return TOOL_SWORD;
        case 256: case 269: case 273: case 277: case 284: return TOOL_SHOVEL;
        case 257: case 270: case 274: case 278: case 285: return TOOL_PICKAXE;
        case 258: case 271: case 275: case 279: case 286: return TOOL_AXE;
        case 290: case 291: case 292: case 293: case 294: return TOOL_HOE;
        case 261: return TOOL_BOW;
        case 359: return TOOL_SHEARS;
    }
    if (id >= 298 && id <= 317) return TOOL_HELMET + ((id - 298) & 3);
    return TOOL_NONE;
}

int enchantability(int id) {
    static const int toolE[5] = { 15, 5, 14, 10, 22 };
    static const int armE[5]  = { 15, 12, 9, 10, 25 };      // leather, chain, iron, diamond, gold
    int m = toolMat(id);
    if (m >= 0) return toolE[m];
    if (id >= 298 && id <= 317) return armE[(id - 298) / 4];
    if (id == 261) return 1;
    if (id == ITEM_BOOK) return 1;
    return 0;
}

bool enchApplies(int e, int id) {
    int k = toolKind(id);
    Item* it = (id > 0 && id < 4096) ? Item::items[id] : 0;
    bool durable = it && it->maxDamage > 0;
    switch (e) {
        case E_PROTECTION:      return k >= TOOL_HELMET && k <= TOOL_BOOTS;
        case E_FEATHER_FALLING: return k == TOOL_BOOTS;
        case E_SHARPNESS: case E_SMITE: case E_BANE: case E_KNOCKBACK: case E_FIRE_ASPECT:
            return k == TOOL_SWORD;
        case E_EFFICIENCY:      return k == TOOL_SHOVEL || k == TOOL_PICKAXE || k == TOOL_AXE || k == TOOL_SHEARS;
        case E_SILK_TOUCH:      return k == TOOL_SHOVEL || k == TOOL_PICKAXE || k == TOOL_AXE || k == TOOL_SHEARS;
        case E_FORTUNE:         return k == TOOL_SHOVEL || k == TOOL_PICKAXE || k == TOOL_AXE;
        case E_UNBREAKING:      return durable;
        case E_POWER:           return k == TOOL_BOW;
    }
    return false;
}

bool isEnchantableForTable(const ItemInstance& it) {
    if (it.isNull() || it.ench) return false;
    if (it.id == ITEM_ENCHANTED_BOOK) return false;
    return enchantability(it.id) > 0;
}

bool repairsWith(int id, const ItemInstance& m) {
    if (m.isNull()) return false;
    int t = toolMat(id);
    if (t < 0 && id >= 298 && id <= 317) {
        static const int armMat[5] = { 0, 2, 2, 3, 4 };     // leather -> leather, chain -> iron
        int a = (id - 298) / 4;
        if (a == 0) return m.id == ITEM_LEATHER;
        t = armMat[a];
    }
    if (t < 0) return false;
    switch (t) {
        case 0: return m.id == BLOCK_PLANKS;
        case 1: return m.id == BLOCK_COBBLESTONE;
        case 2: return m.id == ITEM_IRON_INGOT;
        case 3: return m.id == ITEM_DIAMOND;
        case 4: return m.id == ITEM_GOLD_INGOT;
    }
    return false;
}

unsigned int enchBuildList(Random& rnd, int id, int level) {
    int ability = enchantability(id);
    if (ability <= 0) return 0;
    bool book = (id == ITEM_BOOK);
    level += 1 + rnd.nextInt(ability / 4 + 1) + rnd.nextInt(ability / 4 + 1);
    float f = (rnd.nextFloat() + rnd.nextFloat() - 1.0f) * 0.15f;
    level = (int)floorf(level + level * f + 0.5f);
    if (level < 1) level = 1;

    struct D { int e, l; } avail[E_COUNT]; int na = 0;
    for (int e = 0; e < E_COUNT; e++) {
        if (!book && !enchApplies(e, id)) continue;
        for (int l = kMax[e]; l >= 1; l--)
            if (level >= enchMinPower(e, l) && level <= enchMaxPower(e, l)) { avail[na].e = e; avail[na].l = l; na++; break; }
    }
    D chosen[8]; int nc = 0;
    auto pick = [&]() -> bool {
        if (!na) return false;
        int tot = 0; for (int i = 0; i < na; i++) tot += kWeight[avail[i].e];
        int r = rnd.nextInt(tot);
        for (int i = 0; i < na; i++) {
            r -= kWeight[avail[i].e];
            if (r < 0) { chosen[nc++] = avail[i]; return true; }
        }
        return false;
    };
    if (na && pick()) {
        while (nc < 4 && rnd.nextInt(50) <= level) {
            int last = chosen[nc - 1].e;
            int w = 0;
            for (int i = 0; i < na; i++)
                if (!enchConflicts(avail[i].e, last) && avail[i].e != last) avail[w++] = avail[i];
            na = w;
            if (!na) break;
            pick();
            level /= 2;
        }
    }
    if (book && nc > 1) {                  // books keep one fewer
        int rm = rnd.nextInt(nc);
        for (int i = rm; i < nc - 1; i++) chosen[i] = chosen[i + 1];
        nc--;
    }
    unsigned int out = 0;
    for (int i = 0; i < nc; i++) out = enchPut(out, chosen[i].e, chosen[i].l);
    return out;
}
