#pragma once
// Name tags: a tag's item data indexes a per-world table of names
// (saved in <world>/nametags.dat). data == 0 is a blank tag.
#define NAMETAG_MAX   255
#define NAMETAG_LEN   24

void        nameTagReset();                   // forget everything (leaving a world)
void        nameTagBind(const char* worldDir, bool load);   // bind to a world; load its table
void        nameTagSave();
short       nameTagAdd(const char* name);     // returns data value (>=1), 0 on failure
const char* nameTagGet(short data);           // NULL for blank / unknown

// Easter eggs by mob name.
bool nameUpsideDown(const char* name);        // Dinnerbone / Grumm
bool nameRainbow(const char* name);           // jeb_
