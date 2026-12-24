#ifndef RELAY_STATION_MISSION_H
#define RELAY_STATION_MISSION_H

enum { mission_width = 21, mission_height = 11, mission_relays = 2 };

typedef enum {
    mission_active,
    mission_complete,
    mission_failed,
} MissionStatus;

typedef struct {
    char tiles[mission_height][mission_width];
    int x;
    int y;
    int relays;
    MissionStatus status;
} Mission;

void mission_start(Mission *mission);
void mission_move(Mission *mission, int dx, int dy);

#endif
