#pragma once
#include "world/item/item_instance.h"
#include "world/level/levelgen/Random.h"
// Enchantments after Minecraft 1.12.2.
// ItemInstance::ench packs up to 4 enchantments, one per byte: (enchId + 1) << 4 | level.

enum Ench {
    E_PROTECTION = 0, E_FEATHER_FALLING, E_SHARPNESS, E_SMITE, E_BANE, E_KNOCKBACK,
    E_FIRE_ASPECT, E_EFFICIENCY, E_SILK_TOUCH, E_UNBREAKING, E_FORTUNE, E_POWER,
    E_COUNT
};
enum ToolKind { TOOL_NONE = 0, TOOL_SWORD, TOOL_SHOVEL, TOOL_PICKAXE, TOOL_AXE, TOOL_HOE,
                TOOL_HELMET, TOOL_CHEST, TOOL_LEGS, TOOL_BOOTS, TOOL_BOW, TOOL_SHEARS };

int   enchGet(unsigned int packed, int e);                  // level, 0 if absent
unsigned int enchPut(unsigned int packed, int e, int lvl);  // set / replace (0 lvl removes); no-op if full
int   enchCount(unsigned int packed);
bool  enchAt(unsigned int packed, int idx, int* e, int* lvl);
inline int enchLevelOf(const ItemInstance* it, int e) { return (it && !it->isNull()) ? enchGet(it->ench, e) : 0; }

const char* enchName(int e);
void  enchText(int e, int lvl, char* out, int cap);          // "Sharpness III"
int   enchMaxLevel(int e);
int   enchWeight(int e);                                     // 10 / 5 / 2 / 1
int   enchAnvilMultiplier(int e);                            // 1 / 2 / 4 / 8
int   enchMinPower(int e, int lvl);
int   enchMaxPower(int e, int lvl);
bool  enchConflicts(int a, int b);

int   toolKind(int itemId);
int   enchantability(int itemId);                            // 0 = cannot be table-enchanted
bool  enchApplies(int e, int itemId);                        // not for books
bool  isEnchantableForTable(const ItemInstance& it);         // plain item/book with no enchants
bool  repairsWith(int itemId, const ItemInstance& material); // anvil material repair

// 1.12.2 EnchantmentHelper.buildEnchantmentList; returns packed enchantments
unsigned int enchBuildList(Random& rnd, int itemId, int level);
