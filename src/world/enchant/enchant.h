#pragma once
#include "world/item/item_instance.h"
// ItemInstance::ench = (enchantId << 4) | level.  Enchanted Book keeps the same byte in `data`.
enum { ENCH_NONE = 0, ENCH_SHARPNESS = 1, ENCH_EFFICIENCY = 2, ENCH_UNBREAKING = 3, ENCH_COUNT = 4 };
enum { TOOL_NONE = 0, TOOL_SWORD, TOOL_SHOVEL, TOOL_PICKAXE, TOOL_AXE, TOOL_HOE };

inline int enchId(unsigned char e)  { return e >> 4; }
inline int enchLvl(unsigned char e) { return e & 15; }
inline unsigned char enchMake(int id, int lvl) { return (unsigned char)((id << 4) | (lvl & 15)); }

const char* enchName(int id);
void        enchText(unsigned char e, char* out, int cap);   // "Sharpness II"
int         toolKind(int itemId);
bool        enchCanApply(int itemId, int enchId);
int         enchLevelOf(const ItemInstance* it, int enchId);  // 0 if absent
