#include "mission.h"

#include <string.h>

static const struct {
    const char *name;
    char rows[mission_height][mission_width + 1];
} stages[] = {
    {"Control Room", {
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
    }},
    {"Battery Hall", {
        "#####################",
        "#S....R...#.........#",
        "#.........D....M....#",
        "#.........#.........#",
        "#.........#####.#####",
        "#.........#.........#",
        "#.........#..^^^....#",
        "#.........#.......R.#",
        "#.........#########.#",
        "#.........#........E#",
        "#####################",
    }},
    {"Storm Array", {
        "#####################",
        "#S...R....#.........#",
        "#..###....D.....^...#",
        "#.........#.........#",
        "#####.#########.#####",
        "#.........#....R....#",
        "#.........#..^^^....#",
        "#....R....D.........#",
        "#.........#####.#####",
        "#.........#M.......E#",
        "#####################",
    }},
    {"Power Exchange", {
        "#####################",
        "#S........#.........#",
        "#....R....#..T......#",
        "#.........#.........#",
        "#.........~.........#",
        "#.........#.........#",
        "#..^......####~###~##",
        "#.........#.........#",
        "#.........#....R.M..#",
        "#.........#........E#",
        "#####################",
    }},
};

_Static_assert(sizeof(stages) / sizeof(stages[0]) == mission_count, "Update mission_count");

static void load_stage(Mission *mission, unsigned stage, unsigned completed_moves)
{
    *mission = (Mission){.stage = stage, .completed_moves = completed_moves, .health = mission_max_health};
    for (int y = 0; y < mission_height; ++y) {
        memcpy(mission->tiles[y], stages[stage].rows[y], mission_width);
        for (int x = 0; x < mission_width; ++x) {
            char tile = mission->tiles[y][x];
            if (tile == 'S') {
                mission->x = x;
                mission->y = y;
                mission->tiles[y][x] = '.';
            } else if (tile == 'R') {
                ++mission->required_relays;
            }
        }
    }
}

void mission_start(Mission *mission)
{
    load_stage(mission, 0, 0);
}

bool mission_resume(Mission *mission, unsigned stage, unsigned completed_moves)
{
    if (stage >= mission_count || (stage == 0 && completed_moves != 0))
        return false;
    load_stage(mission, stage, completed_moves);
    return true;
}

void mission_restart(Mission *mission)
{
    load_stage(mission, mission->stage, mission->completed_moves);
}

bool mission_advance(Mission *mission)
{
    if (mission->status != mission_complete || mission->stage + 1 >= mission_count)
        return false;
    load_stage(mission, mission->stage + 1, mission->completed_moves + mission->moves);
    return true;
}

bool mission_toggle_pause(Mission *mission)
{
    if (mission->status == mission_active)
        mission->status = mission_paused;
    else if (mission->status == mission_paused)
        mission->status = mission_active;
    else
        return false;
    return true;
}

const char *mission_name(const Mission *mission)
{
    return stages[mission->stage].name;
}

static bool grid_live_at(const Mission *mission, unsigned turn)
{
    return !mission->grid_disabled && turn % 4 >= 2;
}

bool mission_grid_live(const Mission *mission)
{
    return grid_live_at(mission, mission->turns);
}

bool mission_grid_live_next(const Mission *mission)
{
    return grid_live_at(mission, mission->turns + 1);
}

static void damage(Mission *mission)
{
    if (--mission->health == 0)
        mission->status = mission_failed;
}

static void apply_grid_damage(Mission *mission)
{
    if (mission->tiles[mission->y][mission->x] == '~' && mission_grid_live(mission))
        damage(mission);
}

bool mission_wait(Mission *mission)
{
    if (mission->status != mission_active)
        return false;
    ++mission->turns;
    apply_grid_damage(mission);
    return true;
}

bool mission_use_terminal(Mission *mission)
{
    if (mission->status != mission_active || mission->grid_disabled ||
        mission->tiles[mission->y][mission->x] != 'T')
        return false;
    mission->grid_disabled = true;
    ++mission->turns;
    return true;
}

bool mission_move(Mission *mission, int dx, int dy)
{
    if (mission->status != mission_active ||
        !((dx == 0 && (dy == -1 || dy == 1)) || (dy == 0 && (dx == -1 || dx == 1))))
        return false;

    int x = mission->x + dx;
    int y = mission->y + dy;
    if (x < 0 || x >= mission_width || y < 0 || y >= mission_height)
        return false;

    char tile = mission->tiles[y][x];
    if (tile == '#' || (tile == 'D' && mission->relays == 0) ||
        (tile == 'E' && mission->relays != mission->required_relays))
        return false;

    mission->x = x;
    mission->y = y;
    ++mission->moves;
    ++mission->turns;
    if (tile == 'R') {
        mission->tiles[y][x] = '.';
        ++mission->relays;
    } else if (tile == 'M' && mission->health < mission_max_health) {
        ++mission->health;
        mission->tiles[y][x] = '.';
    } else if (tile == '^') {
        damage(mission);
    } else if (tile == '~') {
        apply_grid_damage(mission);
    } else if (tile == 'E') {
        mission->status = mission_complete;
    }
    return true;
}
