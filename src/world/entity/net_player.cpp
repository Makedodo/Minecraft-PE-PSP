#include "world/entity/net_player.h"
#include "world/entity/entity_types.h"
#include <cmath>

NetPlayer::NetPlayer(Level* level, float x_, float y_, float z_) : super(level) {
    setSize(0.6f, 1.8f);
    entityRendererId = ER_NETPLAYER_RENDERER;
    setPos(x_, y_, z_);
    xo = xOld = x_; yo = yOld = y_; zo = zOld = z_;
    tx = x_; ty = y_; tz = z_;
    tyaw = yRot; tpitch = xRot;
    health = 20;
}

int NetPlayer::getEntityTypeId() const { return EntityTypes::IdZombie; }

static float wrap180(float a) {
    while (a < -180.0f) a += 360.0f;
    while (a >= 180.0f) a -= 360.0f;
    return a;
}

void NetPlayer::tick() {
    xOld = x; yOld = y; zOld = z;
    xo = x; yo = y; zo = z;
    yRotO = yRot; xRotO = xRot;
    tickCount++;

    const float nx = x + (tx - x) * 0.4f;
    const float ny = y + (ty - y) * 0.4f;
    const float nz = z + (tz - z) * 0.4f;
    setPos(nx, ny, nz);

    yRot += wrap180(tyaw - yRot) * 0.4f;
    xRot += (tpitch - xRot) * 0.4f;

    yBodyRotO = yBodyRot; yHeadRotO = yHeadRot;
    float d = wrap180(yRot - yBodyRot);
    yBodyRot += d * 0.3f;
    yHeadRot = yRot;

    const float mdx = x - xo, mdz = z - zo;
    const float sp = sqrtf(mdx * mdx + mdz * mdz) * 4.0f;
    walkAnimSpeedO = walkAnimSpeed;
    walkAnimPosO = walkAnimPos;
    walkAnimSpeed += ((sp > 1.0f ? 1.0f : sp) - walkAnimSpeed) * 0.4f;
    walkAnimPos += walkAnimSpeed;
    oRun = run; run = walkAnimSpeed;
    updateAttackAnim();
}
