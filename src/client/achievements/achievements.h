#pragma once
#include "client/gui/screens/menu.h"

// Global (per install) achievements, saved to achievements.dat.
void achInit();                       // load saved progress (idempotent)
void achTick();                       // call once per game tick (inventory/dimension checks)
void achOnBreak(int blockId);         // after a block was broken and dropped
void achOnCraft(int resultId);
void achOnNameMob();
void achOnAnvil();
void achBindWorld(const char* worldDir);   // progress is stored per world
void achReset();                            // leaving a world        // after an item/block was crafted
void achDrawToast(MenuState& s);      // pop-up in the HUD
int  achCount();
int  achUnlockedCount();

extern bool g_achOpen;                // list screen opened from pause menu
void achListInput(unsigned int pressed);
void achListDraw(MenuState& s);
