#include "../checkpoint.h"

#include <assert.h>
#include <stdio.h>

int main(int argc, char **argv)
{
    if (argc != 3)
        return 2;

    const char *first = argv[1];
    const char *second = argv[2];
    Mission m;
    mission_start(&m);
    assert(!checkpoint_restore(&m, first, second) && m.stage == 0);

    assert(mission_resume(&m, 1, 74));
    assert(mission_move(&m, 1, 0));
    assert(checkpoint_save(&m, first, second));
    mission_start(&m);
    assert(checkpoint_restore(&m, first, second));
    assert(m.stage == 1 && m.completed_moves == 74 && m.moves == 0 && m.relays == 0);

    assert(mission_resume(&m, 2, 99));
    assert(checkpoint_save(&m, first, second));
    assert(checkpoint_restore(&m, first, second));
    assert(m.stage == 2 && m.completed_moves == 99 && m.health == mission_max_health);

    FILE *file = fopen(second, "r+b");
    assert(file);
    assert(fseek(file, 12, SEEK_SET) == 0);
    assert(fputc(0, file) != EOF);
    assert(fclose(file) == 0);
    assert(checkpoint_restore(&m, first, second));
    assert(m.stage == 1 && m.completed_moves == 74);

    assert(checkpoint_save(&m, first, second));
    file = fopen(second, "wb");
    assert(file);
    assert(fputs("RSC1", file) >= 0);
    assert(fclose(file) == 0);
    assert(checkpoint_restore(&m, first, second) && m.stage == 1);

    assert(!mission_resume(&m, mission_count, 0));
    assert(!mission_resume(&m, 0, 1));
    mission_start(&m);
    assert(checkpoint_save(&m, first, second));
    assert(mission_resume(&m, 2, 99));
    assert(checkpoint_restore(&m, first, second));
    assert(m.stage == 0 && m.completed_moves == 0);
    puts("Checkpoint tests passed: empty, round-trip, newest slot, corruption, truncation, restart.");
}
