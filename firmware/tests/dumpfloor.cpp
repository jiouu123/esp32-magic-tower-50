#include "game_core.h"
#include <cstdio>
#include <cstdlib>
using namespace mt;
int main(int argc, char** argv) {
    int fl = argc > 1 ? atoi(argv[1]) : 1;
    const FloorInit& fi = kFloorInit[fl];
    static const char* ln[9] = {"building", "wall", "lava", "door", "stair", "prop", "monster", "npc", "event"};
    uint32_t p = fi.cellOffset;
    for (int l = 0; l < 9; l++) {
        printf("-- %s:", ln[l]);
        for (int i = 0; i < 121; i++) {
            if (fi.mask[l].test(i)) {
                const CellDef& c = kFloorCells[p++];
                printf(" [%d(x%d,y%d) id=%d f=0x%x x=%d,%d,%d]", i, i % 11, i / 11, c.id, c.flags, c.x1, c.x2, c.x3);
            }
        }
        printf("\n");
    }
    printf("doorGroups %d, monsterEvents %d\n", fi.doorGroupCount, fi.monsterEventCount);
    return 0;
}
