#pragma once
#include "client/gui/screens/menu.h"
// Experience, saved per world in <world>/xp.dat.
void xpAdd(int points);
int  xpLevel();
float xpProgress();          // 0..1 towards next level
bool xpSpendLevels(int n);   // false if not enough
void xpBindWorld(const char* worldDir);
void xpSave();
void xpReset();
void xpOnKill(int entityTypeId, bool hostile);
void xpOnBreak(int blockId);
void xpDrawBar(MenuState& s);
