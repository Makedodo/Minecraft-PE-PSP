#ifndef MCPSP_WORLD_ITEM_INSTANCE_H
#define MCPSP_WORLD_ITEM_INSTANCE_H

class Item;
struct World;
class Player;

struct ItemInstance {
    short id;
    short count;
    short data;
    unsigned int  ench;   // up to 4 packed enchantments, see enchant.h
    unsigned char repairCost;   // anvil "prior work" penalty

    ItemInstance() : id(0), count(0), data(0), ench(0), repairCost(0) {}
    ItemInstance(short id, short count, short data) : id(id), count(count), data(data), ench(0), repairCost(0) {}

    Item* getItem() const;

    bool useOn(Player* player, World* world, int x, int y, int z, int face,
               float clickX, float clickY, float clickZ);

    bool isNull() const { return id == 0 || count <= 0; }
    void setNull() { id = 0; count = 0; data = 0; ench = 0; repairCost = 0; }

    bool matches(const ItemInstance* o) const {
        return o && id == o->id && data == o->data && ench == o->ench && repairCost == o->repairCost;
    }

    int  getMaxStackSize() const;
    bool isStackable() const { return getMaxStackSize() > 1; }

    void hurt(int amount);

    ItemInstance remove(int n);

    void useAsFuel();
};

#endif
