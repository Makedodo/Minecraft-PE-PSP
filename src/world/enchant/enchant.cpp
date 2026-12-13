#include "world/enchant/enchant.h"
#include "world/item/item.h"
#include <cstdio>

const char* enchName(int id) {
    switch (id) {
        case ENCH_SHARPNESS:  return "Sharpness";
        case ENCH_EFFICIENCY: return "Efficiency";
        case ENCH_UNBREAKING: return "Unbreaking";
    }
    return "";
}

void enchText(unsigned char e, char* out, int cap) {
    static const char* rn[] = { "", " I", " II", " III", " IV", " V" };
    int l = enchLvl(e); if (l > 5) l = 5;
    snprintf(out, cap, "%s%s", enchName(enchId(e)), rn[l]);
}

int toolKind(int id) {
    switch (id) {
        case 267: case 268: case 272: case 276: case 283: return TOOL_SWORD;
        case 256: case 269: case 273: case 277: case 284: return TOOL_SHOVEL;
        case 257: case 270: case 274: case 278: case 285: return TOOL_PICKAXE;
        case 258: case 271: case 275: case 279: case 286: return TOOL_AXE;
        case 290: case 291: case 292: case 293: case 294: return TOOL_HOE;
    }
    return TOOL_NONE;
}

bool enchCanApply(int itemId, int e) {
    int k = toolKind(itemId);
    Item* it = (itemId > 0 && itemId < 4096) ? Item::items[itemId] : 0;
    if (e == ENCH_SHARPNESS)  return k == TOOL_SWORD;
    if (e == ENCH_EFFICIENCY) return k == TOOL_SHOVEL || k == TOOL_PICKAXE || k == TOOL_AXE;
    if (e == ENCH_UNBREAKING) return it && it->maxDamage > 0;
    return false;
}

int enchLevelOf(const ItemInstance* it, int e) {
    if (!it || it->isNull()) return 0;
    return enchId(it->ench) == e ? enchLvl(it->ench) : 0;
}
