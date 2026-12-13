#include "world/nametag/nametag.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <strings.h>

static char s_names[NAMETAG_MAX][NAMETAG_LEN + 1];
static int  s_count = 0;
static char s_dir[360] = "";

void nameTagReset() { s_count = 0; s_dir[0] = 0; }

static void readFile() {
    char p[400]; snprintf(p, sizeof p, "%s/nametags.dat", s_dir);
    FILE* f = fopen(p, "r");
    if (!f) return;
    char line[64];
    while (s_count < NAMETAG_MAX && fgets(line, sizeof line, f)) {
        size_t n = strlen(line);
        while (n && (line[n-1] == '\n' || line[n-1] == '\r')) line[--n] = 0;
        if (!n) continue;
        strncpy(s_names[s_count], line, NAMETAG_LEN); s_names[s_count][NAMETAG_LEN] = 0;
        s_count++;
    }
    fclose(f);
}

void nameTagBind(const char* worldDir, bool load) {
    if (!worldDir || !*worldDir) return;
    if (!strcmp(s_dir, worldDir)) return;
    bool had = s_count > 0;
    snprintf(s_dir, sizeof s_dir, "%s", worldDir);
    if (!had) { if (load) readFile(); }
}

void nameTagSave() {
    if (!s_dir[0] || !s_count) return;
    char p[400]; snprintf(p, sizeof p, "%s/nametags.dat", s_dir);
    FILE* f = fopen(p, "w");
    if (!f) return;
    for (int i = 0; i < s_count; i++) fprintf(f, "%s\n", s_names[i]);
    fclose(f);
}

short nameTagAdd(const char* name) {
    if (!name || !*name) return 0;
    for (int i = 0; i < s_count; i++)
        if (!strcmp(s_names[i], name)) return (short)(i + 1);
    if (s_count >= NAMETAG_MAX) return 0;
    strncpy(s_names[s_count], name, NAMETAG_LEN); s_names[s_count][NAMETAG_LEN] = 0;
    s_count++;
    nameTagSave();
    return (short)s_count;
}

const char* nameTagGet(short data) {
    if (data < 1 || data > s_count) return 0;
    return s_names[data - 1];
}

bool nameUpsideDown(const char* n) {
    return n && n[0] && (!strcasecmp(n, "Dinnerbone") || !strcasecmp(n, "Grumm"));
}
bool nameRainbow(const char* n) { return n && !strcmp(n, "jeb_"); }
