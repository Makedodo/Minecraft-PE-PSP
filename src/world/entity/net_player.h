#ifndef MCPSP_WORLD_ENTITY_NET_PLAYER_H
#define MCPSP_WORLD_ENTITY_NET_PLAYER_H

#include "world/entity/mob.h"

// Another player on a multiplayer server. Moved only by network packets.
class NetPlayer : public Mob {
    typedef Mob super;
public:
    NetPlayer(Level* level, float x, float y, float z);

    virtual void tick();
    virtual void aiStep() {}
    virtual int  getEntityTypeId() const;
    virtual bool isPickable() { return false; }
    virtual bool isPushable() { return false; }
    virtual bool removeWhenFarAway() { return false; }
    virtual bool hurt(Entity*, int) { return false; }

    void setTarget(float x, float y, float z) { tx = x; ty = y; tz = z; }
    void addTarget(float dx, float dy, float dz) { tx += dx; ty += dy; tz += dz; }
    void setTargetRot(float yaw, float pitch) { tyaw = yaw; tpitch = pitch; }

private:
    float tx, ty, tz, tyaw, tpitch;
};

#endif
