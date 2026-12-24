#include "mission.h"

#include <string.h>

static const char layout[mission_height][mission_width + 1] = {
    "#####################",
    "#S....#.....#......E#",
    "#.###.#.###.#.#######",
    "#...#...#R#.........#",
    "###.#####.#.#####.#.#",
    "#...#.....#....R#.#.#",
    "#.#.#.#####.#####.#.#",
    "#.#...#...#.......#.#",
    "#.#####.^.#########.#",
    "#...................#",
    "#####################",
};

void mission_start(Mission *mission)
{
    *mission = (Mission){0};
    for (int y = 0; y < mission_height; ++y) {
        memcpy(mission->tiles[y], layout[y], mission_width);
        for (int x = 0; x < mission_width; ++x) {
            if (mission->tiles[y][x] == 'S') {
                mission->x = x;
                mission->y = y;
                mission->tiles[y][x] = '.';
            }
        }
    }
}

void mission_move(Mission *mission, int dx, int dy)
{
    if (mission->status != mission_active)
        return;

    int x = mission->x + dx;
    int y = mission->y + dy;
    if (x < 0 || x >= mission_width || y < 0 || y >= mission_height)
        return;

    char tile = mission->tiles[y][x];
    if (tile == '#' || (tile == 'E' && mission->relays != mission_relays))
        return;

    mission->x = x;
    mission->y = y;
    if (tile == 'R') {
        mission->tiles[y][x] = '.';
        ++mission->relays;
    } else if (tile == '^') {
        mission->status = mission_failed;
    } else if (tile == 'E') {
        mission->status = mission_complete;
    }
}
