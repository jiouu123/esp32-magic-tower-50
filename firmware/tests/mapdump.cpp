#include "game_core.h"
#include <cstdio>
#include <cstdlib>
using namespace mt;
int main(int argc, char** argv) {
    int fl = argc > 1 ? atoi(argv[1]) : 1;
    GameCore g;
    g.debugJump(fl, 0);
    const FloorState& st = g.state(fl);
    printf("=== floor %d ===\n", fl);
    for (int y = 0; y < 11; y++) {
        for (int x = 0; x < 11; x++) {
            int i = y * 11 + x;
            char ch = '.';
            const Cell& w = st.cells[L_WALL][i];
            const Cell& m = st.cells[L_MONSTER][i]; const Cell& p = st.cells[L_PROP][i];
            const Cell& d = st.cells[L_DOOR][i]; const Cell& s = st.cells[L_STAIR][i]; const Cell& n = st.cells[L_NPC][i];
            const Cell& e = st.cells[L_EVENT][i]; const Cell& b = st.cells[L_BUILDING][i]; const Cell& l = st.cells[L_LAVA][i];
            if (w.id && !(w.flags & F_HIDDEN)) ch = (w.flags & F_SECRET) ? '~' : ((w.flags & F_APPEAR_PUZZLE) ? 'W' : '#');
            else if (l.id && !(l.flags & F_HIDDEN)) ch = '*';
            else if (d.id && !(d.flags & F_HIDDEN)) ch = (d.id == 1001) ? 'y' : (d.id == 1002) ? 'b' : (d.id == 1003) ? 'r' : (d.id == 1004) ? 'L' : (d.id == 1005) ? 'G' : 'D';
            else if (s.id && !(s.flags & F_HIDDEN)) ch = (s.id == 1) ? '^' : 'v';
            else if (b.id && !(b.flags & F_HIDDEN)) ch = 'B';
            else if (p.id && !(p.flags & F_HIDDEN)) ch = 'P';
            else if (m.id && !(m.flags & F_HIDDEN)) ch = (m.id >= 100 && m.id < 134 && m.id != L_MONSTER) ? (char)('A' + (m.id - 100) % 26) : 'M';
            else if (n.id && !(n.flags & F_HIDDEN)) ch = 'N';
            else if (e.id && !(e.flags & F_HIDDEN)) ch = 'E';
            printf("%c", ch);
        }
        printf("\n");
    }
    // 详细列表
    static const char* ln[9] = {"building", "wall", "lava", "door", "stair", "prop", "monster", "npc", "event"};
    for (int l = 0; l < 9; l++) {
        bool any = false;
        for (int i = 0; i < 121; i++) {
            const Cell& c = st.cells[l][i];
            if (c.id != 0 && l != L_WALL) {
                if (!any) { printf("  %s:", ln[l]); any = true; }
                printf(" %d:%.0d", i, c.id);
                if (c.flags & F_HIDDEN) printf("h");
                if (c.flags & F_FIRST_ATTACK) printf("!");
            }
        }
        if (any) printf("\n");
    }
    return 0;
}
