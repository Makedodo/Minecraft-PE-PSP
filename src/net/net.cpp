#include "net/net.h"
#include "world/level/world.h"
#include "world/level/level.h"
#include "world/level/chunk/chunk.h"
#include "world/level/tile/tile.h"
#include "world/entity/local_player.h"
#include "world/entity/net_player.h"
#include "client/player/player_state.h"
#include "client/gui/hud.h"
#include "platform/path.h"
#include <pspkernel.h>
#include <pspnet.h>
#include <pspnet_inet.h>
#include <pspnet_apctl.h>
#include <pspnet_resolver.h>
#include <psputility.h>
#include <psputility_netmodules.h>
#include <netinet/in.h>
#include <zlib.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

extern bool g_worldBuilt;
extern World g_world;

namespace Net {

enum State { IDLE, REQUESTED, WIFI, DIALOG, CONNECTING, LOGIN, PLAY, FAILED, CLOSED };
static bool s_dialogStarted = false;

static volatile int s_state = IDLE;
static char  s_host[96], s_name[20], s_msg[96];
static int   s_port = 25565;
static int   s_sock = -1;
static bool  s_netUp = false;
static int   s_compress = -1;           // threshold, -1 = off
static int   s_dimension = 0;
static int   s_ox = 0, s_oz = 0;
static bool  s_haveOrigin = false;
static int   s_tpTimer = 0;

// ---- receive ring (producer: net thread, consumer: main thread) -----------
static const int RING = 256 * 1024;
static unsigned char* s_ring = 0;
static volatile int s_head = 0, s_tail = 0;
static unsigned char* s_raw = 0;        // one packet, as received
static unsigned char* s_pkt = 0;        // one packet, decompressed
static const int PKT_MAX = 256 * 1024;

static int ringCount() { return (s_head - s_tail + RING) % RING; }

// ---- helpers ---------------------------------------------------------------

static void setMsg(const char* m) { snprintf(s_msg, sizeof(s_msg), "%s", m); }
const char* statusText() { return s_msg; }
bool active() { return s_state != IDLE; }
bool inGame() { return s_state == PLAY; }

struct Out {
    unsigned char b[1200];
    int n;
    Out() : n(0) {}
    void u8(int v) { if (n < (int)sizeof(b)) b[n++] = (unsigned char)v; }
    void var(unsigned int v) { do { unsigned char t = v & 0x7F; v >>= 7; if (v) t |= 0x80; u8(t); } while (v); }
    void i16(int v) { u8(v >> 8); u8(v); }
    void i32(int v) { u8(v >> 24); u8(v >> 16); u8(v >> 8); u8(v); }
    void i64(long long v) { for (int s = 56; s >= 0; s -= 8) u8((int)(v >> s)); }
    void f32(float f) { unsigned int u; memcpy(&u, &f, 4); i32((int)u); }
    void f64(double d) { unsigned long long u; memcpy(&u, &d, 8); i64((long long)u); }
    void str(const char* s) { int l = (int)strlen(s); var(l); for (int i = 0; i < l; i++) u8(s[i]); }
    void pos(int x, int y, int z) {
        unsigned long long v = ((unsigned long long)(x & 0x3FFFFFF) << 38) |
                               ((unsigned long long)(y & 0xFFF) << 26) |
                               (unsigned long long)(z & 0x3FFFFFF);
        i64((long long)v);
    }
};

static bool sendAll(const unsigned char* d, int n) {
    while (n > 0) {
        int r = (int)sceNetInetSend(s_sock, d, n, 0);
        if (r <= 0) return false;
        d += r; n -= r;
    }
    return true;
}

static void sendPacket(int id, const Out& body) {
    if (s_sock < 0) return;
    Out p;
    p.var(id);
    for (int i = 0; i < body.n; i++) p.u8(body.b[i]);
    Out f;
    unsigned int len = p.n + (s_compress >= 0 ? 1 : 0);   // + "data length = 0"
    f.var(len);
    if (s_compress >= 0) f.u8(0);
    for (int i = 0; i < p.n; i++) f.u8(p.b[i]);
    sendAll(f.b, f.n);
}

struct In {
    const unsigned char* p; const unsigned char* e; bool ok;
    In(const unsigned char* a, int n) : p(a), e(a + n), ok(true) {}
    int u8() { if (p >= e) { ok = false; return 0; } return *p++; }
    unsigned int var() {
        unsigned int r = 0; int s = 0;
        for (;;) { int b = u8(); if (!ok) return 0; r |= (unsigned int)(b & 0x7F) << s; if (!(b & 0x80)) break; s += 7; if (s > 35) { ok = false; return 0; } }
        return r;
    }
    int i16() { int a = u8(); int b = u8(); return (short)((a << 8) | b); }
    int i32() { unsigned int v = 0; for (int i = 0; i < 4; i++) v = (v << 8) | (unsigned)u8(); return (int)v; }
    unsigned long long u64() { unsigned long long v = 0; for (int i = 0; i < 8; i++) v = (v << 8) | (unsigned)u8(); return v; }
    float f32() { unsigned int u = (unsigned int)i32(); float f; memcpy(&f, &u, 4); return f; }
    double f64() { unsigned long long u = u64(); double d; memcpy(&d, &u, 8); return d; }
    void skip(int n) { if (n < 0 || e - p < n) { ok = false; p = e; } else p += n; }
    int str(char* out, int cap) {
        int l = (int)var(); if (!ok || l < 0 || e - p < l) { ok = false; return 0; }
        int c = l < cap - 1 ? l : cap - 1;
        memcpy(out, p, c); out[c] = 0; p += l; return c;
    }
    int left() const { return (int)(e - p); }
};

// ---- block id translation (Java 1.12 -> this game) --------------------------

static unsigned char mapBlock(int jid, int* data) {
    if (jid == 0) return BLOCK_AIR;
    if (jid >= 198) {
        switch (jid) {
            case 201: case 202: case 206: return BLOCK_END_STONE;
            case 208: return 3;
            case 217: return BLOCK_AIR;
            default:  return 1;
        }
    }
    switch (jid) {
        case 95:  return 20;                          // stained glass
        case 160: return 102;                         // stained glass pane
        case 159: return 172;                         // stained clay
        case 161: *data = (*data & 1) + 4; return 18; // acacia/dark oak leaves -> leaves
        case 162: *data = (*data & 1) + 0; return 17; // acacia/dark oak log
        default: break;
    }
    if (jid < 256 && Tile::tiles[jid]) return (unsigned char)jid;
    return 1;
}

// ---- chunk data ------------------------------------------------------------

static unsigned long long s_longs[1700];
static unsigned char s_col[16 * 16][WORLD_H];
static unsigned char s_dat[16 * 16][WORLD_H / 2];

static void handleChunk(In& in) {
    int jcx = in.i32(), jcz = in.i32();
    bool groundUp = in.u8() != 0;
    unsigned int mask = in.var();
    int size = (int)in.var();
    if (!in.ok || !s_haveOrigin || size < 0 || size > in.left()) return;
    const int cx = jcx - (s_ox >> 4), cz = jcz - (s_oz >> 4);
    if (!worldChunkInBounds(cx, cz) || !worldChunkReady(&g_world, cx, cz)) return;

    In d(in.p, size);
    const int x0 = cx * 16, z0 = cz * 16;
    if (groundUp) {
        memset(s_col, 0, sizeof(s_col));
        memset(s_dat, 0, sizeof(s_dat));
    } else {
        for (int i = 0; i < 256; i++) {
            blockColumnGet(&g_world, x0 + (i & 15), z0 + (i >> 4), s_col[i]);
            worldDataColumnGet(&g_world, x0 + (i & 15), z0 + (i >> 4), s_dat[i]);
        }
    }

    for (int sec = 0; sec < 16; sec++) {
        if (!(mask & (1u << sec))) continue;
        int bpb = d.u8();
        int palLen = (int)d.var();
        if (!d.ok || palLen < 0 || palLen > 4096) return;
        static int pal[4096];
        for (int i = 0; i < palLen; i++) pal[i] = (int)d.var();
        int nl = (int)d.var();
        if (!d.ok || nl < 0 || nl > 1700 || bpb < 1 || bpb > 14) return;
        for (int i = 0; i < nl; i++) s_longs[i] = d.u64();
        d.skip(2048);                                   // block light
        if (s_dimension == 0) d.skip(2048);             // sky light
        if (!d.ok) return;
        if (sec >= WORLD_H / 16) continue;              // above our height limit

        const unsigned int vmask = (1u << bpb) - 1u;
        for (int by = 0; by < 16; by++)
            for (int bz = 0; bz < 16; bz++)
                for (int bx = 0; bx < 16; bx++) {
                    const int n = (by * 16 + bz) * 16 + bx;
                    const int bit = n * bpb;
                    const int li = bit >> 6, off = bit & 63;
                    if (li >= nl) continue;
                    unsigned long long v = s_longs[li] >> off;
                    if (off + bpb > 64 && li + 1 < nl) v |= s_longs[li + 1] << (64 - off);
                    unsigned int st = (unsigned int)(v & vmask);
                    if (palLen > 0) st = (st < (unsigned)palLen) ? (unsigned)pal[st] : 0;
                    int data = st & 15;
                    unsigned char id = mapBlock((int)(st >> 4), &data);
                    const int y = sec * 16 + by;
                    const int ci = bz * 16 + bx;
                    s_col[ci][y] = id;
                    unsigned char& nb = s_dat[ci][y >> 1];
                    nb = (y & 1) ? (unsigned char)((nb & 0x0F) | (data << 4))
                                 : (unsigned char)((nb & 0xF0) | data);
                }
    }

    for (int i = 0; i < 256; i++) {
        blockColumnPut(&g_world, x0 + (i & 15), z0 + (i >> 4), s_col[i]);
        worldDataColumnPut(&g_world, x0 + (i & 15), z0 + (i >> 4), s_dat[i]);
    }
    worldSlot(&g_world, cx, cz)->unsaved = true;
    worldInitChunkLight(&g_world, cx, cz);
    for (int dz = -1; dz <= 1; dz++)
        for (int dx = -1; dx <= 1; dx++) {
            const int nx = cx + dx, nz = cz + dz;
            if (!worldChunkInBounds(nx, nz) || !worldChunkReady(&g_world, nx, nz)) continue;
            for (int y = 8; y < WORLD_H; y += 16)
                worldMarkDirty(&g_world, nx * 16 + 8, y, nz * 16 + 8);
        }
}

static void setBlockJava(int jx, int jy, int jz, unsigned int state) {
    const int x = jx - s_ox, z = jz - s_oz;
    if (!s_haveOrigin || jy < 0 || jy >= WORLD_H || x < 0 || z < 0 || x >= WORLD_W || z >= WORLD_D) return;
    if (!worldReady(&g_world, x, z)) return;
    int data = state & 15;
    unsigned char id = mapBlock((int)(state >> 4), &data);
    worldSetBlockAndData(&g_world, x, jy, z, id, (unsigned char)data);
}

// ---- remote players --------------------------------------------------------

struct Remote { int jeid; int localId; };
static Remote s_remote[32];

static NetPlayer* findRemote(int jeid) {
    for (int i = 0; i < 32; i++)
        if (s_remote[i].localId && s_remote[i].jeid == jeid) {
            Entity* e = g_level.getEntity(s_remote[i].localId);
            if (e && !e->removed) return (NetPlayer*)e;
            s_remote[i].localId = 0;
        }
    return 0;
}

static void removeRemote(int jeid) {
    for (int i = 0; i < 32; i++)
        if (s_remote[i].localId && s_remote[i].jeid == jeid) {
            Entity* e = g_level.getEntity(s_remote[i].localId);
            if (e) e->remove();
            s_remote[i].localId = 0;
        }
}

static void clearRemotes() {
    for (int i = 0; i < 32; i++)
        if (s_remote[i].localId) {
            Entity* e = g_level.getEntity(s_remote[i].localId);
            if (e) e->remove();
            s_remote[i].localId = 0;
        }
}

static void spawnRemote(int jeid, double x, double y, double z, float yaw, float pitch) {
    if (findRemote(jeid)) removeRemote(jeid);
    int slot = -1;
    for (int i = 0; i < 32; i++) if (!s_remote[i].localId) { slot = i; break; }
    if (slot < 0) return;
    NetPlayer* np = new NetPlayer(&g_level, (float)(x - s_ox), (float)y, (float)(z - s_oz));
    np->setTargetRot(yaw, pitch);
    g_level.addEntity(np);
    s_remote[slot].jeid = jeid;
    s_remote[slot].localId = np->entityId;
}

// ---- chat ------------------------------------------------------------------

static void chatFromJson(const char* js) {
    // Pull out the "text" values; join the first two with ": " for chat.type.text.
    char out[200]; int n = 0;
    bool isChat = strstr(js, "chat.type.text") != 0;
    int count = 0;
    const char* p = js;
    while ((p = strstr(p, "\"text\":\"")) != 0) {
        p += 8;
        char piece[120]; int m = 0;
        while (*p && *p != '"' && m < 118) {
            if (*p == '\\' && p[1]) p++;
            piece[m++] = *p++;
        }
        piece[m] = 0;
        if (!m) continue;
        if (isChat && count == 1 && n < 197) { out[n++] = '>'; out[n++] = ' '; }
        else if (isChat && count == 0 && n < 197) { out[n++] = '<'; }
        for (int i = 0; i < m && n < 196; i++) out[n++] = piece[i];
        if (isChat && count == 0 && n < 197) out[n++] = '>';
        count++;
    }
    out[n] = 0;
    if (n) hudChatMessage(out);
}

// ---- play packet handling --------------------------------------------------

static void sendTeleportConfirm(int id) { Out o; o.var(id); sendPacket(0x00, o); }

static void sendPosLook(bool force) {
    LocalPlayer* p = g_level.player;
    if (!p || !s_haveOrigin) return;
    static float lx, ly, lz, lyaw, lpitch; static int lastSent = 0;
    const float fy = p->y - PLAYER_EYE;
    const bool moved = p->x != lx || fy != ly || p->z != lz || p->yRot != lyaw || p->xRot != lpitch;
    if (!moved && !force && ++lastSent < 20) return;
    lastSent = 0; lx = p->x; ly = fy; lz = p->z; lyaw = p->yRot; lpitch = p->xRot;
    Out o;
    o.f64(p->x + s_ox); o.f64(fy); o.f64(p->z + s_oz);
    o.f32(p->yRot); o.f32(p->xRot);
    o.u8(p->onGround ? 1 : 0);
    sendPacket(0x0E, o);
}

static void handlePlay(int id, In& in) {
    LocalPlayer* p = g_level.player;
    switch (id) {
    case 0x1F: {                                    // keep alive
        unsigned long long v = in.u64();
        Out o; o.i64((long long)v); sendPacket(0x0B, o);
        break;
    }
    case 0x23: {                                    // join game
        in.i32(); in.u8();
        s_dimension = in.i32();
        setMsg("Connected");
        hudChatMessage("Connected to server");
        Out o;                                      // client settings
        o.str("en_US"); o.u8(6); o.var(0); o.u8(1); o.u8(0x7F); o.var(1);
        sendPacket(0x04, o);
        break;
    }
    case 0x35: {                                    // respawn
        s_dimension = in.i32();
        break;
    }
    case 0x2F: {                                    // position and look
        double x = in.f64(), y = in.f64(), z = in.f64();
        float yaw = in.f32(), pitch = in.f32();
        int flags = in.u8();
        int tid = (int)in.var();
        if (!in.ok || !p) break;
        if (!s_haveOrigin) {
            s_ox = ((int)floor(x) & ~15) - 128;
            s_oz = ((int)floor(z) & ~15) - 128;
            s_haveOrigin = true;
        }
        float nx = (float)(x - s_ox), ny = (float)y + PLAYER_EYE, nz = (float)(z - s_oz);
        if (flags & 0x01) nx = p->x + (float)x;
        if (flags & 0x02) ny = p->y + (float)y;
        if (flags & 0x04) nz = p->z + (float)z;
        p->setPos(nx, ny, nz);
        p->xo = p->xOld = nx; p->yo = p->yOld = ny; p->zo = p->zOld = nz;
        p->xd = p->yd = p->zd = 0.0f;
        p->yRot = (flags & 0x08) ? p->yRot + yaw : yaw;
        p->xRot = (flags & 0x10) ? p->xRot + pitch : pitch;
        sendTeleportConfirm(tid);
        sendPosLook(true);
        s_tpTimer = 1;
        break;
    }
    case 0x20: handleChunk(in); break;
    case 0x1D: {                                    // unload chunk: nothing to do, streaming evicts
        break;
    }
    case 0x0B: {                                    // block change
        unsigned long long v = in.u64();
        unsigned int st = in.var();
        int x = (int)(v >> 38); if (x >= (1 << 25)) x -= (1 << 26);
        int y = (int)((v >> 26) & 0xFFF);
        int z = (int)(v & 0x3FFFFFF); if (z >= (1 << 25)) z -= (1 << 26);
        if (in.ok) setBlockJava(x, y, z, st);
        break;
    }
    case 0x10: {                                    // multi block change
        int cx = in.i32(), cz = in.i32();
        int n = (int)in.var();
        for (int i = 0; i < n && in.ok; i++) {
            int hz = in.u8(); int y = in.u8(); unsigned int st = in.var();
            if (in.ok) setBlockJava(cx * 16 + (hz >> 4), y, cz * 16 + (hz & 15), st);
        }
        break;
    }
    case 0x0F: {                                    // chat
        static char js[1024];
        in.str(js, sizeof(js));
        if (in.ok) chatFromJson(js);
        break;
    }
    case 0x1A: {                                    // disconnect
        static char js[512];
        in.str(js, sizeof(js));
        chatFromJson(js);
        setMsg("Disconnected by server");
        s_state = CLOSED;
        break;
    }
    case 0x41: {                                    // update health
        float hp = in.f32();
        if (in.ok && hp <= 0.0f) { Out o; o.var(0); sendPacket(0x03, o); }
        break;
    }
    case 0x05: {                                    // spawn player
        int eid = (int)in.var();
        in.skip(16);
        double x = in.f64(), y = in.f64(), z = in.f64();
        float yaw = in.u8() * 360.0f / 256.0f, pitch = in.u8() * 360.0f / 256.0f;
        if (in.ok) spawnRemote(eid, x, y, z, yaw, pitch);
        break;
    }
    case 0x32: {                                    // destroy entities
        int n = (int)in.var();
        for (int i = 0; i < n && in.ok; i++) removeRemote((int)in.var());
        break;
    }
    case 0x26: case 0x27: case 0x28: {              // entity move / look
        int eid = (int)in.var();
        NetPlayer* np = findRemote(eid);
        if (!np || !in.ok) break;
        if (id != 0x28) {
            float dx = in.i16() / 4096.0f, dy = in.i16() / 4096.0f, dz = in.i16() / 4096.0f;
            np->addTarget(dx, dy, dz);
        }
        if (id != 0x26) {
            float yaw = in.u8() * 360.0f / 256.0f, pitch = in.u8() * 360.0f / 256.0f;
            np->setTargetRot(yaw, pitch);
        }
        break;
    }
    case 0x4C: {                                    // entity teleport
        int eid = (int)in.var();
        NetPlayer* np = findRemote(eid);
        double x = in.f64(), y = in.f64(), z = in.f64();
        float yaw = in.u8() * 360.0f / 256.0f, pitch = in.u8() * 360.0f / 256.0f;
        if (np && in.ok) { np->setTarget((float)(x - s_ox), (float)y, (float)(z - s_oz)); np->setTargetRot(yaw, pitch); }
        break;
    }
    default: break;
    }
}

static void handleLogin(int id, In& in) {
    switch (id) {
    case 0x00: { static char js[512]; in.str(js, sizeof(js)); setMsg("Login refused"); chatFromJson(js); s_state = FAILED; break; }
    case 0x01: setMsg("Server needs online-mode login (unsupported)"); hudChatMessage("Server is online-mode: set online-mode=false"); s_state = FAILED; break;
    case 0x02: s_state = PLAY; setMsg("Logged in"); break;
    case 0x03: s_compress = (int)in.var(); break;
    default: break;
    }
}

// ---- packet pump (main thread) ---------------------------------------------

static bool ringPeekVar(int* val, int* used) {
    unsigned int r = 0; int s = 0; int cnt = ringCount();
    for (int i = 0; i < 5; i++) {
        if (i >= cnt) return false;
        int b = s_ring[(s_tail + i) % RING];
        r |= (unsigned int)(b & 0x7F) << s; s += 7;
        if (!(b & 0x80)) { *val = (int)r; *used = i + 1; return true; }
    }
    s_state = FAILED; setMsg("Bad packet"); return false;
}

static void pump() {
    for (int guard = 0; guard < 64; guard++) {
        int len, used;
        if (!ringPeekVar(&len, &used)) return;
        if (len < 0 || len > PKT_MAX) { s_state = FAILED; setMsg("Packet too large"); return; }
        if (ringCount() < used + len) return;
        s_tail = (s_tail + used) % RING;
        for (int i = 0; i < len; i++) s_raw[i] = s_ring[(s_tail + i) % RING];
        s_tail = (s_tail + len) % RING;

        const unsigned char* data = s_raw; int dlen = len;
        if (s_compress >= 0) {
            In h(s_raw, len);
            unsigned int ul = h.var();
            if (!h.ok) continue;
            if (ul == 0) { data = h.p; dlen = h.left(); }
            else {
                if (ul > (unsigned)PKT_MAX) continue;
                uLongf out = ul;
                if (uncompress(s_pkt, &out, h.p, (uLong)h.left()) != Z_OK) continue;
                data = s_pkt; dlen = (int)out;
            }
        }
        In in(data, dlen);
        int id = (int)in.var();
        if (!in.ok) continue;
        if (s_state == LOGIN) handleLogin(id, in);
        else if (s_state == PLAY) handlePlay(id, in);
        if (s_state != LOGIN && s_state != PLAY) return;
    }
}

// ---- connection thread -----------------------------------------------------

static int netThread(SceSize, void*);
static int s_initStep = 0, s_initRet = 0;

static int s_modRet1 = 1, s_modRet2 = 1;   // >0 = not tried yet

static bool loadModules() {
    if (s_modRet1 == 0 && s_modRet2 == 0) return true;
    s_modRet1 = sceUtilityLoadNetModule(PSP_NET_MODULE_COMMON);
    s_modRet2 = sceUtilityLoadNetModule(PSP_NET_MODULE_INET);
    // The psp-net crate loads these two as well; harmless if they fail.
    sceUtilityLoadNetModule(PSP_NET_MODULE_PARSEURI);
    sceUtilityLoadNetModule(PSP_NET_MODULE_HTTP);
    return s_modRet1 == 0 && s_modRet2 == 0;
}

static bool netBringUp();
void preload() { loadModules(); netBringUp(); }   // init right at start, memory is free

static bool netBringUp() {
    if (s_netUp) return true;
    int r;
    if (!loadModules()) {
        s_initStep = s_modRet1 != 0 ? 1 : 2;
        s_initRet = s_modRet1 != 0 ? s_modRet1 : s_modRet2;
        return false;
    }
    s_initStep = 3; r = sceNetInit(0x20000, 0x20, 0x1000, 0x20, 0x1000);
    if (r < 0) {                                   // maybe the modules were not linked yet: retry once
        sceKernelDelayThread(200 * 1000);
        r = sceNetInit(0x20000, 0x20, 0x1000, 0x20, 0x1000);
    }
    if (r < 0) { s_initRet = r; return false; }
    s_initStep = 4; r = sceNetInetInit();
    if (r < 0) { s_initRet = r; return false; }
    s_initStep = 5; r = sceNetResolverInit();
    if (r < 0) { s_initRet = r; return false; }
    s_initStep = 6; r = sceNetApctlInit(10 * 1024, 0x30);
    if (r < 0) { s_initRet = r; return false; }
    s_netUp = true;
    return true;
}

// Same approach as ClassiCube: try connection profiles 1..23, skipping empty ones.
static int s_profile = 1, s_wifiPhase = 0, s_wifiTries = 0, s_lastApState = -1;
static const int NET_PROFILE_LAST = 23;
static const unsigned int ERR_BAD_NETCONF = 0x80110601u;

static void wifiStep() {
    if (s_wifiPhase == 0) {
        int r = sceNetApctlConnect(s_profile);
        if ((unsigned)r == ERR_BAD_NETCONF && s_profile < NET_PROFILE_LAST) { s_profile++; return; }
        if (r != 0) {
            char m[96];
            snprintf(m, sizeof(m), "Wi-Fi: connect error %08X (profile %d)", (unsigned)r, s_profile);
            setMsg(m); s_state = FAILED; return;
        }
        s_wifiPhase = 1; s_wifiTries = 0; s_lastApState = -1;
        return;
    }
    int st = 0;
    int r = sceNetApctlGetState(&st);
    if (r != 0) { char m[96]; snprintf(m, sizeof(m), "Wi-Fi: state error %08X", (unsigned)r); setMsg(m); s_state = FAILED; return; }
    if (st == PSP_NET_APCTL_STATE_GOT_IP) {
        s_state = CONNECTING;
        setMsg("Wi-Fi: connected");
        int th = sceKernelCreateThread("net", netThread, 0x22, 0x10000, PSP_THREAD_ATTR_USER, 0);
        if (th >= 0) sceKernelStartThread(th, 0, 0);
        else { setMsg("Thread error"); s_state = FAILED; }
        return;
    }
    if (st != s_lastApState) {
        s_lastApState = st;
        char m[96];
        const char* what = st == PSP_NET_APCTL_STATE_SCANNING ? "scanning" :
                           st == PSP_NET_APCTL_STATE_JOINING ? "joining" :
                           st == PSP_NET_APCTL_STATE_GETTING_IP ? "getting IP" : "waiting";
        snprintf(m, sizeof(m), "Wi-Fi profile %d: %s...", s_profile, what);
        setMsg(m);
    }
    if (++s_wifiTries > 400) {                     // ~20 s, then the next profile
        sceNetApctlDisconnect();
        if (s_profile >= NET_PROFILE_LAST) { setMsg("Wi-Fi: timed out"); s_state = FAILED; return; }
        s_profile++; s_wifiPhase = 0;
    }
}

static bool wifiConnect() {
    int st = 0;
    sceNetApctlGetState(&st);
    if (st == PSP_NET_APCTL_STATE_GOT_IP) return true;
    int r = sceNetApctlConnect(1);
    if (r < 0) {
        char m[96];
        snprintf(m, sizeof(m), "Wi-Fi: connect error %08X (check profile 1)", (unsigned)r);
        setMsg(m);
        return false;
    }
    int lastSt = -1;
    for (int i = 0; i < 400; i++) {                  // up to 40 s
        sceNetApctlGetState(&st);
        if (st != lastSt) {
            char m[64];
            snprintf(m, sizeof(m), "Wi-Fi: state %d/4", st);
            setMsg(m);
            lastSt = st;
        }
        if (st == PSP_NET_APCTL_STATE_GOT_IP) return true;
        sceKernelDelayThread(100 * 1000);
        if (s_state != CONNECTING) return false;
    }
    setMsg("Wi-Fi: timeout (is the WLAN switch on? profile 1 saved?)");
    return false;
}

static int netThread(SceSize, void*) {
    setMsg("Wi-Fi: connected");

    s_ring = (unsigned char*)malloc(RING);
    s_raw  = (unsigned char*)malloc(PKT_MAX);
    s_pkt  = (unsigned char*)malloc(PKT_MAX);
    if (!s_ring || !s_raw || !s_pkt) {
        free(s_ring); free(s_raw); free(s_pkt); s_ring = s_raw = s_pkt = 0;
        setMsg("Out of memory"); s_state = FAILED; sceKernelExitDeleteThread(0); return 0;
    }

    setMsg("Resolving...");
    struct in_addr ip;
    memset(&ip, 0, sizeof(ip));
    unsigned a, b, c, d;
    char tail;
    if (sscanf(s_host, "%u.%u.%u.%u%c", &a, &b, &c, &d, &tail) == 4 && a < 256 && b < 256 && c < 256 && d < 256) {
        unsigned char* bp = (unsigned char*)&ip;     // network byte order in memory
        bp[0] = (unsigned char)a; bp[1] = (unsigned char)b; bp[2] = (unsigned char)c; bp[3] = (unsigned char)d;
    } else {
        static char rbuf[1024];
        int rid = 0;
        if (sceNetResolverCreate(&rid, rbuf, sizeof(rbuf)) < 0 ||
            sceNetResolverStartNtoA(rid, s_host, &ip, 5, 3) < 0) {
            setMsg("Cannot resolve host"); s_state = FAILED;
            sceKernelExitDeleteThread(0); return 0;
        }
        sceNetResolverDelete(rid);
    }

    setMsg("Connecting...");
    s_sock = sceNetInetSocket(AF_INET, SOCK_STREAM, 0);
    if (s_sock < 0) { setMsg("Socket error"); s_state = FAILED; sceKernelExitDeleteThread(0); return 0; }
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = (unsigned short)(((s_port & 0xFF) << 8) | ((s_port >> 8) & 0xFF));
    sa.sin_addr = ip;
    if (sceNetInetConnect(s_sock, (struct sockaddr*)&sa, sizeof(sa)) < 0) {
        setMsg("Cannot connect to server");
        sceNetInetClose(s_sock); s_sock = -1; s_state = FAILED;
        sceKernelExitDeleteThread(0); return 0;
    }

    s_compress = -1;
    s_state = LOGIN;
    setMsg("Logging in...");
    { Out o; o.var(340); o.str(s_host); o.u8(s_port >> 8); o.u8(s_port); o.var(2); sendPacket(0x00, o); }
    { Out o; o.str(s_name); sendPacket(0x00, o); }

    unsigned char tmp[2048];
    while (s_state == LOGIN || s_state == PLAY) {
        int n = (int)sceNetInetRecv(s_sock, tmp, sizeof(tmp), 0);
        if (n <= 0) {
            if (s_state == LOGIN || s_state == PLAY) { setMsg("Connection lost"); s_state = CLOSED; }
            break;
        }
        for (int i = 0; i < n;) {
            int free_ = RING - 1 - ringCount();
            if (free_ <= 0) { sceKernelDelayThread(5000); if (s_state != LOGIN && s_state != PLAY) break; continue; }
            int c = n - i < free_ ? n - i : free_;
            for (int k = 0; k < c; k++) s_ring[(s_head + k) % RING] = tmp[i + k];
            s_head = (s_head + c) % RING;
            i += c;
        }
    }
    sceKernelExitDeleteThread(0);
    return 0;
}

// ---- public API ------------------------------------------------------------

static void wipeDir(const char* path) {
    SceUID d = sceIoDopen(path);
    if (d < 0) return;
    SceIoDirent e;
    memset(&e, 0, sizeof(e));
    while (sceIoDread(d, &e) > 0) {
        if (e.d_name[0] == '.') { memset(&e, 0, sizeof(e)); continue; }
        char sub[400];
        snprintf(sub, sizeof(sub), "%s/%s", path, e.d_name);
        if (FIO_S_ISDIR(e.d_stat.st_mode)) { wipeDir(sub); sceIoRmdir(sub); }
        else sceIoRemove(sub);
        memset(&e, 0, sizeof(e));
    }
    sceIoDclose(d);
}

void request(const char* host, int port, const char* name) {
    if (s_state != IDLE) return;
    snprintf(s_host, sizeof(s_host), "%s", host);
    snprintf(s_name, sizeof(s_name), "%s", (name && name[0]) ? name : "PSPPlayer");
    s_port = port > 0 ? port : 25565;
    s_haveOrigin = false; s_compress = -1; s_dimension = 0; s_head = s_tail = 0;
    memset(s_remote, 0, sizeof(s_remote));
    wipeDir(savePath("saves/_net"));
    setMsg("Loading world...");
    s_state = REQUESTED;
}

void tick() {
    if (s_state == IDLE) return;
    {
        static char last[96];
        if (strcmp(last, s_msg) != 0) { snprintf(last, sizeof(last), "%s", s_msg); hudChatMessage(last); }
    }
    if (!s_haveOrigin && g_level.player) {          // hold still until the server places us
        g_level.player->xd = g_level.player->yd = g_level.player->zd = 0.0f;
    }
    if (s_state == REQUESTED) {
        if (g_worldBuilt && g_level.player) {
            // Module loading and sceNet*Init run on the main thread, like the SDK samples.
            if (!netBringUp()) {
                char m[96];
                snprintf(m, sizeof(m), "Network init failed: step %d err %08X", s_initStep, (unsigned)s_initRet);
                setMsg(m); s_state = FAILED; return;
            }
            s_profile = 1; s_wifiPhase = 0;
            s_state = WIFI;
            setMsg("Wi-Fi: starting...");
        }
        return;
    }
    if (s_state == WIFI) { wifiStep(); return; }
    if (s_state == DIALOG) return;
    if (s_state == FAILED || s_state == CLOSED) {
        return;
    }
    if (s_state == PLAY || s_state == LOGIN) pump();
    if (s_state == PLAY) {
        sendPosLook(false);
    }
}

bool wantNetconf() { return false; }   // the system dialog is no longer used
void netconfStarted() { s_dialogStarted = true; }

void netconfDone() {
    if (s_state != DIALOG) return;
    int st = 0;
    sceNetApctlGetState(&st);
    if (st != PSP_NET_APCTL_STATE_GOT_IP) {
        setMsg("Wi-Fi: not connected (choose a connection in the dialog)");
        s_state = FAILED;
        return;
    }
    s_state = CONNECTING;
    setMsg("Wi-Fi: connected");
    int th = sceKernelCreateThread("net", netThread, 0x22, 0x10000, PSP_THREAD_ATTR_USER, 0);
    if (th >= 0) sceKernelStartThread(th, 0, 0);
    else { setMsg("Thread error"); s_state = FAILED; }
}

void shutdown() {
    if (s_state == IDLE) return;
    s_state = IDLE;
    if (s_sock >= 0) { sceNetInetClose(s_sock); s_sock = -1; }
    sceKernelDelayThread(50 * 1000);
    clearRemotes();
    free(s_ring); free(s_raw); free(s_pkt);
    s_ring = s_raw = s_pkt = 0;
    s_head = s_tail = 0;
    s_haveOrigin = false;
}

void sendChat(const char* msg) {
    if (s_state != PLAY || !msg || !msg[0]) return;
    Out o; o.str(msg); sendPacket(0x02, o);
}

void sendSwing() {
    if (s_state != PLAY) return;
    Out o; o.var(0); sendPacket(0x1D, o);
}

void sendDig(int x, int y, int z) {
    if (s_state != PLAY || !s_haveOrigin) return;
    sendSwing();
    { Out o; o.var(0); o.pos(x + s_ox, y, z + s_oz); o.u8(1); sendPacket(0x14, o); }
    { Out o; o.var(2); o.pos(x + s_ox, y, z + s_oz); o.u8(1); sendPacket(0x14, o); }
}

void sendPlace(int x, int y, int z, int face, float cx, float cy, float cz,
               int blockId, int data, int hotbarSlot) {
    if (s_state != PLAY || !s_haveOrigin) return;
    { Out o; o.i16(36 + hotbarSlot); o.i16(blockId); o.u8(64); o.i16(data); o.u8(0); sendPacket(0x1B, o); }
    { Out o; o.i16(hotbarSlot); sendPacket(0x1A, o); }
    Out o;
    o.pos(x + s_ox, y, z + s_oz);
    o.var(face); o.var(0);
    o.f32(cx); o.f32(cy); o.f32(cz);
    sendPacket(0x1F, o);
    sendSwing();
}

}
