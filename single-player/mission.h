#ifndef RELAY_STATION_MISSION_H
#define RELAY_STATION_MISSION_H

#include <stdbool.h>

enum { mission_width = 21, mission_height = 11, mission_count = 3, mission_max_health = 3 };

typedef enum {
    mission_active,
    mission_paused,
    mission_complete,
    mission_failed,
} MissionStatus;

typedef struct {
    char tiles[mission_height][mission_width];
    int x;
    int y;
    int relays;
    int required_relays;
    int health;
    unsigned moves;
    unsigned completed_moves;
    unsigned stage;
    MissionStatus status;
} Mission;

void mission_start(Mission *mission);
bool mission_resume(Mission *mission, unsigned stage, unsigned completed_moves);
void mission_restart(Mission *mission);
bool mission_advance(Mission *mission);
bool mission_toggle_pause(Mission *mission);
bool mission_move(Mission *mission, int dx, int dy);
const char *mission_name(const Mission *mission);


#endif
