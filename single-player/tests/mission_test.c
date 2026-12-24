#include "../mission.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;

static void verify(bool passed, const char *description)
{
    printf("%s %02u - %s\n", passed ? "ok" : "not ok", ++checks, description);
    if (!passed)
        exit(EXIT_FAILURE);
}

static bool walk(Mission *mission, const char *route)
{
    for (; *route; ++route) {
        int dx = (*route == 'R') - (*route == 'L');
        int dy = (*route == 'D') - (*route == 'U');
        if (!mission_move(mission, dx, dy))
            return false;
    }
    return true;
}

static void movement_and_pause(void)
{
    Mission m;
    mission_start(&m);
    verify(m.stage == 0 && m.status == mission_active, "New campaign starts in the first active area");
    verify(strcmp(mission_name(&m), "Control Room") == 0, "First area exposes its name");
    verify(m.x == 1 && m.y == 1 && m.tiles[1][1] == '.', "Spawn is on walkable ground");
    verify(m.relays == 0 && m.required_relays == 2, "First area starts with two outstanding relays");
    verify(m.moves == 0 && m.completed_moves == 0 && m.health == mission_max_health, "Campaign counters and health initialize");
    verify(mission_move(&m, 1, 0) && m.x == 2 && m.y == 1, "One cardinal step updates position");
    verify(m.moves == 1, "A successful step counts once");
    verify(!mission_move(&m, 0, -1) && m.y == 1 && m.moves == 1, "Wall blocks movement and move count");
    verify(!mission_move(&m, 1, 1), "Diagonal movement is rejected");
    verify(!mission_move(&m, 0, 0), "Zero movement is rejected");
    verify(!mission_move(&m, 2, 0), "A step cannot jump over tiles");
    verify(mission_toggle_pause(&m) && m.status == mission_paused, "Active area can be paused");
    verify(!mission_move(&m, -1, 0) && m.x == 2 && m.moves == 1, "Paused movement leaves state intact");
    verify(!mission_advance(&m), "Paused area cannot advance");
    verify(mission_toggle_pause(&m) && m.status == mission_active, "Pause can be resumed");
    verify(mission_move(&m, -1, 0) && m.moves == 2, "Movement resumes after unpausing");
    verify(!mission_advance(&m) && m.stage == 0, "Incomplete area cannot advance");
    m.tiles[1][2] = 'E';
    verify(!mission_move(&m, 1, 0) && m.x == 1, "Exit blocks a player with outstanding relays");
    m.tiles[1][2] = 'D';
    verify(!mission_move(&m, 1, 0), "Gate blocks a player with no relay");
    m.relays = 1;
    verify(mission_move(&m, 1, 0), "First relay opens the gate");
}

static void items_and_failure(void)
{
    Mission m;
    mission_start(&m);
    m.tiles[1][2] = 'R';
    m.tiles[1][3] = '^';
    m.tiles[1][4] = 'M';
    verify(mission_move(&m, 1, 0) && m.relays == 1, "Stepping on a relay restores it");
    verify(m.tiles[1][2] == '.', "Collected relay is removed from the map");
    verify(walk(&m, "LR") && m.relays == 1, "A relay cannot be collected twice");
    verify(mission_move(&m, 1, 0) && m.health == 2, "An electrified tile costs one health");
    verify(m.status == mission_active, "Nonfatal damage leaves the area active");
    verify(mission_move(&m, 1, 0) && m.health == mission_max_health, "Medkit restores one health");
    verify(m.tiles[1][4] == '.', "Used medkit is removed from the map");
    m.tiles[1][5] = 'M';
    verify(mission_move(&m, 1, 0) && m.tiles[1][5] == 'M' && m.health == mission_max_health,
           "Medkit remains available at full health");
    verify(walk(&m, "LLRLRL") && m.status == mission_failed && m.health == 0, "Third hit ends the area");
    verify(!mission_move(&m, 1, 0) && !mission_toggle_pause(&m) && !mission_advance(&m),
           "Failed area accepts only restart through the campaign controls");
    mission_restart(&m);
    verify(m.status == mission_active && m.health == mission_max_health, "Retry restores the player");
    verify(m.x == 1 && m.y == 1 && m.relays == 0 && m.moves == 0, "Retry restores position, relays and move count");
    verify(m.tiles[1][2] == '.' && m.tiles[3][9] == 'R', "Retry reloads original tiles");
}

static void campaign(void)
{
    static const char first[] = "DDRRDDDDRRUURRRRUUDDLLLLDDLLUUUULLUURRRRDDRRUURRRRDDDDRRRRLLLLUURRUURRRRRR";
    static const char second[] = "RRRRRRRRDRRRRRRDDDRRRDDRDD";
    static const char third[] = "RRRRRDDLDDDDRRRRRRRUURRRRDDLDDRRRR";
    Mission m;
    mission_start(&m);
    verify(walk(&m, first) && m.status == mission_complete, "Control Room can be completed from its real spawn");
    verify(m.relays == m.required_relays && m.moves == strlen(first), "First route counts both relays and all steps");
    verify(!mission_move(&m, 0, 1) && !mission_toggle_pause(&m), "Completed area locks movement and pause");
    verify(mission_advance(&m) && m.stage == 1 && strcmp(mission_name(&m), "Battery Hall") == 0,
           "First exit unlocks Battery Hall");
    verify(m.completed_moves == strlen(first) && m.moves == 0 && m.relays == 0, "Advancing banks moves and resets local counters");
    verify(m.health == mission_max_health && m.required_relays == 2, "Battery Hall starts with full health and two relays");
    verify(walk(&m, "R"), "Battery Hall allows movement at its spawn");
    mission_restart(&m);
    verify(m.stage == 1 && m.completed_moves == strlen(first) && m.moves == 0, "Retry retains stage and completed moves");
    verify(walk(&m, second) && m.status == mission_complete, "Battery Hall can be completed");
    verify(mission_advance(&m) && m.stage == 2 && strcmp(mission_name(&m), "Storm Array") == 0,
           "Second exit unlocks Storm Array");
    verify(m.required_relays == 3 && m.relays == 0 && m.moves == 0, "Final area starts with three relays");
    verify(walk(&m, third) && m.status == mission_complete, "Storm Array can be completed");
    verify(m.relays == 3 && m.health == mission_max_health, "Final route collects all three relays without damage");
    verify(m.completed_moves + m.moves == strlen(first) + strlen(second) + strlen(third), "Campaign total counts all completed routes");
    verify(!mission_advance(&m) && m.stage == 2, "Final exit does not advance beyond the campaign");
    mission_start(&m);
    verify(m.stage == 0 && m.completed_moves == 0 && m.status == mission_active, "New campaign clears prior progress");
    verify(m.required_relays == 2 && m.tiles[3][9] == 'R', "New campaign reconstructs first area objectives");
}

int main(void)
{
    movement_and_pause();
    items_and_failure();
    campaign();
    if (checks != 50)
        return EXIT_FAILURE;
    puts("All 50 checks passed.");
    return EXIT_SUCCESS;
}
