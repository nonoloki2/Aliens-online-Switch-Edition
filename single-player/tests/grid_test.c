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

static Mission power_exchange(void)
{
    Mission mission;
    if (!mission_resume(&mission, 3, 132))
        exit(EXIT_FAILURE);
    return mission;
}

static bool walk(Mission *mission, const char *route)
{
    for (; *route; ++route) {
        if (!mission_move(mission, (*route == 'R') - (*route == 'L'), (*route == 'D') - (*route == 'U')))
            return false;
    }
    return true;
}

static void pulse_timing(void)
{
    Mission m = power_exchange();
    verify(m.stage == 3 && strcmp(mission_name(&m), "Power Exchange") == 0, "Fourth area has its own name and index");
    verify(m.x == 1 && m.y == 1 && m.required_relays == 2, "Fourth area loads its spawn and objectives");
    verify(m.turns == 0 && !m.grid_disabled && !mission_grid_live(&m), "Grid begins enabled in a safe phase");
    verify(!mission_grid_live_next(&m), "Preview marks turn one safe");
    verify(mission_wait(&m) && m.turns == 1 && m.moves == 0, "Waiting advances time without moving");
    verify(!mission_grid_live(&m) && mission_grid_live_next(&m), "Preview warns before first live phase");
    verify(mission_wait(&m) && m.turns == 2 && mission_grid_live(&m), "Turn two energizes the grid");
    verify(mission_wait(&m) && m.turns == 3 && mission_grid_live(&m), "Turn three remains live");
    verify(!mission_grid_live_next(&m), "Preview identifies the end of the pulse");
    verify(mission_wait(&m) && m.turns == 4 && !mission_grid_live(&m), "Pulse repeats after four turns");
}

static void grid_crossing(void)
{
    Mission m = power_exchange();
    m.x = 9;
    m.y = 4;
    verify(m.tiles[4][10] == '~', "Central crossing contains the pulsing grid");
    verify(mission_move(&m, 1, 0) && m.turns == 1 && m.health == 3, "Entering while safe leaves health intact");
    verify(mission_wait(&m) && m.health == 2, "Waiting on the grid as it turns live costs health");
    verify(m.moves == 1 && m.x == 10 && m.y == 4, "Grid damage during a wait leaves position and move count intact");
    verify(mission_move(&m, 1, 0) && m.turns == 3 && m.health == 2, "Leaving for normal floor avoids additional damage");
    verify(mission_move(&m, -1, 0) && m.turns == 4 && m.health == 2, "Reentering after the pulse is safe");
    verify(mission_wait(&m) && m.turns == 5 && m.health == 2, "Waiting on safe grid does not harm the player");
    verify(mission_wait(&m) && m.turns == 6 && m.health == 1, "The next live pulse still causes damage");
    verify(mission_wait(&m) && m.health == 0 && m.status == mission_failed, "Live grid damage can end the area");
    verify(!mission_wait(&m) && !mission_move(&m, 1, 0) && m.turns == 7, "Defeat freezes time and movement");
}

static void terminal_controls(void)
{
    Mission m = power_exchange();
    verify(!mission_use_terminal(&m) && m.turns == 0, "Interaction away from terminal is ignored");
    m.x = 13;
    m.y = 2;
    verify(m.tiles[2][13] == 'T', "Power Exchange places a terminal on the right side");
    verify(mission_toggle_pause(&m) && !mission_use_terminal(&m) && !m.grid_disabled, "Paused player cannot operate terminal");
    verify(mission_toggle_pause(&m) && mission_use_terminal(&m), "Terminal accepts interaction after resuming");
    verify(m.grid_disabled && m.turns == 1 && m.moves == 0, "Terminal disables the grid in one turn without movement");
    verify(!mission_use_terminal(&m) && m.turns == 1, "Using a disabled terminal twice has no effect");
    verify(mission_wait(&m) && !mission_grid_live(&m) && !mission_grid_live_next(&m), "Disabled grid stays safe during a live phase");
    m.x = 9;
    m.y = 4;
    verify(mission_move(&m, 1, 0) && m.health == 3 && m.turns == 3, "Disabled grid crossing is safe during the live phase");
    mission_restart(&m);
    verify(!m.grid_disabled && m.turns == 0 && m.tiles[2][13] == 'T', "Retry restores the grid and terminal");
    verify(m.stage == 3 && m.completed_moves == 132, "Retry preserves the checkpoint for the fourth area");
}

static void action_boundaries(void)
{
    Mission m = power_exchange();
    verify(!mission_move(&m, 0, -1) && m.turns == 0, "Wall contact does not advance time");
    verify(!mission_move(&m, 2, 0) && m.turns == 0, "Invalid long step does not advance time");
    verify(mission_toggle_pause(&m) && !mission_wait(&m) && m.turns == 0, "Wait is rejected while paused");
    verify(mission_toggle_pause(&m) && mission_move(&m, 1, 0) && m.turns == 1, "First legal step advances time once");
    m.tiles[1][3] = 'D';
    verify(!mission_move(&m, 1, 0) && m.turns == 1, "Locked gate leaves pulse timing unchanged");
    m.tiles[1][3] = 'E';
    verify(!mission_move(&m, 1, 0) && m.turns == 1, "Locked exit leaves pulse timing unchanged");
    m.tiles[1][3] = '^';
    verify(mission_move(&m, 1, 0) && m.health == 2, "Existing hazards remain independent of the grid");
    verify(mission_wait(&m) && m.health == 2, "Waiting on a static hazard does not apply a second entry hit");
    verify(mission_resume(&m, 2, 99) && m.turns == 0 && m.moves == 0, "Loading an older area clears turn progress");
    verify(!m.grid_disabled && !mission_use_terminal(&m), "Older area resumes without a terminal or inherited grid state");
}

static void complete_power_exchange(void)
{
    Mission m = power_exchange();
    verify(walk(&m, "RRRRDDD") && m.relays == 1, "Route restores the first relay before the crossing");
    verify(walk(&m, "RRRRR") && m.x == 10 && m.y == 4 && m.health == 3, "Route reaches the central crossing during a safe turn");
    verify(walk(&m, "RRRUU") && m.tiles[m.y][m.x] == 'T', "Route reaches the actual terminal");
    verify(mission_use_terminal(&m) && m.grid_disabled, "Route disables the southern grid");
    verify(walk(&m, "RDDDDDDR") && m.relays == 2 && m.health == 3, "Route crosses the southern grid and restores the second relay");
    verify(walk(&m, "DRRRR") && m.status == mission_complete, "Route reaches the final exit");
    verify(m.turns == m.moves + 1, "Move count excludes the terminal interaction");
    verify(!mission_wait(&m) && !mission_use_terminal(&m), "Campaign completion blocks further turns");
    verify(!mission_advance(&m) && m.stage == 3, "Campaign ends after Power Exchange");
    mission_start(&m);
    verify(m.stage == 0 && m.turns == 0 && !m.grid_disabled && m.completed_moves == 0, "New campaign clears the prior grid state");
}

int main(void)
{
    pulse_timing();
    grid_crossing();
    terminal_controls();
    action_boundaries();
    complete_power_exchange();
    if (checks != 50)
        return EXIT_FAILURE;
    puts("All 50 grid checks passed.");
    return EXIT_SUCCESS;
}
