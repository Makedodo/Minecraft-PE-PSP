#ifndef MCPSP_NET_NET_H
#define MCPSP_NET_NET_H

// Minimal Minecraft Java 1.12.2 (protocol 340) client, offline-mode servers only.
namespace Net {

bool active();                 // a multiplayer session was requested / is running
bool inGame();                 // logged in and playing
void request(const char* host, int port, const char* name);
void tick();                   // main thread, once per game tick
void shutdown();               // leave the server, free everything

void sendChat(const char* msg);
void sendDig(int x, int y, int z);
void sendPlace(int x, int y, int z, int face, float cx, float cy, float cz,
               int blockId, int data, int hotbarSlot);
void sendSwing();

const char* statusText();
void preload();               // call once at program start

// System "Network Connection" dialog (like other PSP games), driven by the menu loop.
bool wantNetconf();
void netconfStarted();
void netconfDone();

}

#endif
