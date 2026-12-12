#include "world/entity/end_crystal.h"
#include "world/entity/entity_types.h"
#include "world/level/level.h"
#include "world/level/world.h"
#include "nbt/compound_tag.h"
#include <cmath>

EndCrystal::EndCrystal(Level* level) : super(level), time(0) {
    init();
}

EndCrystal::EndCrystal(Level* level, float x, float y, float z) : super(level), time(0) {
    init();
    setPos(x, y, z);
    xo = xOld = x; yo = yOld = y; zo = zOld = z;
}

void EndCrystal::init() {
    entityRendererId = ER_ENDCRYSTAL_RENDERER;
    setSize(1.0f, 1.0f);
    heightOffset = bbHeight / 2.0f;
    makeStepSound = false;
    xd = yd = zd = 0.0f;
}

void EndCrystal::tick() {
    xOld = x; yOld = y; zOld = z;
    xo = x; yo = y; zo = z;
    time++;
}

bool EndCrystal::hurt(Entity*, int) {
    if (removed) return false;
    remove();
    worldExplode(level->w, x, y, z, 4.0f, false);
    return true;
}

int EndCrystal::getEntityTypeId() const { return EntityTypes::IdEndCrystal; }

void EndCrystal::addAdditonalSaveData(CompoundTag*) {}
void EndCrystal::readAdditionalSaveData(CompoundTag*) {}
