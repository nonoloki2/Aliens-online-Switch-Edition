#include <stdio.h>
#include <switch.h>
#include <sys/stat.h>

#include "checkpoint.h"

static const char first_slot[] = "sdmc:/switch/relay-station/checkpoint-a.bin";
static const char second_slot[] = "sdmc:/switch/relay-station/checkpoint-b.bin";

static const char *save_progress(const Mission *mission)
{
    mkdir("sdmc:/switch", 0777);
    mkdir("sdmc:/switch/relay-station", 0777);
    return checkpoint_save(mission, first_slot, second_slot)
        ? "Area checkpoint saved."
        : "Could not save to the SD card. You can keep playing.";
}

static void draw(const Mission *mission, const char *progress_message)
{
    consoleClear();
    printf("RELAY STATION  %u/%u  %s\n", mission->stage + 1, mission_count, mission_name(mission));
    printf("Relays: %d/%d   Health: %d/%d   Moves: %u\n\n",
           mission->relays, mission->required_relays, mission->health, mission_max_health, mission->moves);
    if (mission->stage + 1 == mission_count) {
        const char *grid = mission->grid_disabled ? "DISABLED" : mission_grid_live(mission) ? "LIVE" : "SAFE";
        printf("Grid: %s   Next: %s   Turn: %u\n\n",
               grid, mission_grid_live_next(mission) ? "LIVE" : "SAFE", mission->turns);
    }
    for (int y = 0; y < mission_height; ++y) {
        for (int x = 0; x < mission_width; ++x) {
            char tile = mission->tiles[y][x];
            char visible = tile == '.' || (tile == 'D' && mission->relays > 0) ? ' ' : tile;
            if (visible == '~' && !mission_grid_live(mission))
                visible = '=';
            putchar(x == mission->x && y == mission->y ? '@' : visible);
            putchar(' ');
        }
        putchar('\n');
    }

    if (mission->status == mission_complete) {
        if (mission->stage + 1 == mission_count)
            printf("\nStation online. Total successful moves: %u\nY: new campaign\n",
                   mission->completed_moves + mission->moves);
        else
            puts("\nArea complete. A: next area");
    } else if (mission->status == mission_failed)
        puts("\nHealth depleted. X: retry this area.");
    else if (mission->status == mission_paused)
        puts("\nPaused. B: resume");
    else if (mission->stage + 1 == mission_count)
        puts("\nT terminal (A)   ~ live grid   = safe grid   ZL: wait");
    else
        puts("\nR relay   D gate   M medkit   ^ hazard   E exit");
    puts("D-pad: move   B: pause   X: restart area   +: exit");
    if (progress_message)
        puts(progress_message);
    consoleUpdate(NULL);
}

int main(void)
{
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    Mission mission;
    mission_start(&mission);
    const char *progress_message = checkpoint_restore(&mission, first_slot, second_slot)
        ? "Continued from the saved area." : NULL;
    draw(&mission, progress_message);

    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 pressed = padGetButtonsDown(&pad);
        if (pressed & HidNpadButton_Plus)
            break;
        if (pressed & HidNpadButton_X)
            mission_restart(&mission);
        else if ((pressed & HidNpadButton_Y) && mission.status == mission_complete &&
                 mission.stage + 1 == mission_count) {
            mission_start(&mission);
            progress_message = save_progress(&mission);
        } else if (pressed & HidNpadButton_A) {
            if (mission_advance(&mission))
                progress_message = save_progress(&mission);
            else
                mission_use_terminal(&mission);
        } else if (pressed & HidNpadButton_ZL)
            mission_wait(&mission);
        else if (pressed & HidNpadButton_B)
            mission_toggle_pause(&mission);
        else if (pressed & HidNpadButton_Up)
            mission_move(&mission, 0, -1);
        else if (pressed & HidNpadButton_Down)
            mission_move(&mission, 0, 1);
        else if (pressed & HidNpadButton_Left)
            mission_move(&mission, -1, 0);
        else if (pressed & HidNpadButton_Right)
            mission_move(&mission, 1, 0);
        else {
            consoleUpdate(NULL);
            continue;
        }
        draw(&mission, progress_message);
    }

    consoleExit(NULL);
    return 0;
}
