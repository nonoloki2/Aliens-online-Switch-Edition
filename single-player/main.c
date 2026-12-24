#include <stdio.h>
#include <switch.h>

#include "mission.h"

static void draw(const Mission *mission)
{
    consoleClear();
    puts("RELAY STATION\n");
    printf("Relays restored: %d / %d\n\n", mission->relays, mission_relays);
    for (int y = 0; y < mission_height; ++y) {
        for (int x = 0; x < mission_width; ++x) {
            char tile = mission->tiles[y][x];
            char visible = tile == '.' ? ' ' : tile;
            putchar(x == mission->x && y == mission->y ? '@' : visible);
            putchar(' ');
        }
        putchar('\n');
    }

    if (mission->status == mission_complete)
        puts("\nMission complete. The station is online.");
    else if (mission->status == mission_failed)
        puts("\nMission failed. The floor is electrified.");
    else
        puts("\nRestore both R relays, avoid ^, then reach E.");
    puts("D-pad: move   X: restart   +: exit");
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
    draw(&mission);

    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 pressed = padGetButtonsDown(&pad);
        if (pressed & HidNpadButton_Plus)
            break;
        if (pressed & HidNpadButton_X)
            mission_start(&mission);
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
        draw(&mission);
    }

    consoleExit(NULL);
    return 0;
}
