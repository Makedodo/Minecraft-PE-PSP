#ifndef MCPSP_WORLD_DIMENSION_H
#define MCPSP_WORLD_DIMENSION_H

#include <stddef.h>

struct World;

// Nether and End support. The overworld lives in the save folder itself, the
// other two in DIM-1/ and DIM1/ inside it, each with its own chunks.dat and
// entities.dat. level.dat (player, time, current dimension) stays at the root.
namespace Dimension {

enum { NETHER = -1, OVERWORLD = 0, END = 1 };

// Data value of a BLOCK_PORTAL cell.
enum { PORTAL_X = 0, PORTAL_Z = 1, PORTAL_END = 2 };

enum Arrival { ARRIVE_PORTAL, ARRIVE_END, ARRIVE_SPAWN };

int  current();
void set(int dim);

// Folder holding the chunks and entities of `dim`; creates it if needed.
void folder(const char* root, int dim, char* out, size_t cap);

// A trip is requested on the main thread; the game saves, unloads, loads the
// target dimension and then calls arrive().
void request(int dim, Arrival how);
bool pending();
int  target();
void cancel();
void arrive(World* w);

void tickPlayer();

// Flint and steel used on air cell (x,y,z). True if a portal was lit.
bool tryLight(World* w, int x, int y, int z);

}

#endif
