#ifndef MCPSP_CLIENT_END_CRYSTAL_RENDERER_H
#define MCPSP_CLIENT_END_CRYSTAL_RENDERER_H

#include "client/renderer/entity/entity_renderer.h"

class EndCrystalRenderer : public EntityRenderer {
public:
    EndCrystalRenderer() { shadowRadius = 0.0f; }
    virtual void render(Entity* entity, float x, float y, float z, float rot, float a);
};

#endif
