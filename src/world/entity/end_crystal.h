#ifndef MCPSP_WORLD_ENTITY_END_CRYSTAL_H
#define MCPSP_WORLD_ENTITY_END_CRYSTAL_H

#include "world/entity/entity.h"

// Floating crystal on top of an End pillar. Any hit makes it explode.
class EndCrystal : public Entity {
    typedef Entity super;
public:
    EndCrystal(Level* level);
    EndCrystal(Level* level, float x, float y, float z);

    virtual void tick();
    virtual int  getEntityTypeId() const;
    virtual float getShadowHeightOffs() { return 0.0f; }
    virtual bool  isPickable() { return !removed; }
    virtual bool  hurt(Entity* source, int damage);

    virtual void addAdditonalSaveData(CompoundTag* tag);
    virtual void readAdditionalSaveData(CompoundTag* tag);

    int time;

private:
    void init();
};

#endif
