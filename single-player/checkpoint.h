#ifndef RELAY_STATION_CHECKPOINT_H
#define RELAY_STATION_CHECKPOINT_H

#include "mission.h"

bool checkpoint_restore(Mission *mission, const char *first_slot, const char *second_slot);
bool checkpoint_save(const Mission *mission, const char *first_slot, const char *second_slot);

#endif
