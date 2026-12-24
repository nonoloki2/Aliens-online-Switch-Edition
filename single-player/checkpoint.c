#include "checkpoint.h"

#include <stdint.h>
#include <stdio.h>

enum { word_bytes = 4, record_words = 4, record_bytes = 2 * record_words * word_bytes };
static const uint32_t signature = UINT32_C(0x31435352);

typedef struct {
    uint32_t generation;
    uint32_t stage;
    uint32_t moves;
} Checkpoint;

static uint32_t read_word(const unsigned char *bytes)
{
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 |
           (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static void write_word(unsigned char *bytes, uint32_t value)
{
    for (unsigned i = 0; i < word_bytes; ++i)
        bytes[i] = (unsigned char)(value >> (8 * i));
}

static Checkpoint read_slot(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file)
        return (Checkpoint){0};

    unsigned char record[record_bytes];
    size_t length = fread(record, 1, sizeof(record), file);
    bool end = fgetc(file) == EOF && feof(file) && !ferror(file);
    fclose(file);
    if (length != sizeof(record) || !end || read_word(record) != signature)
        return (Checkpoint){0};

    for (unsigned i = 0; i < record_words; ++i) {
        const unsigned char *word = record + i * word_bytes;
        if (read_word(word) != ~read_word(word + record_words * word_bytes))
            return (Checkpoint){0};
    }

    Checkpoint checkpoint = {
        .generation = read_word(record + word_bytes),
        .stage = read_word(record + 2 * word_bytes),
        .moves = read_word(record + 3 * word_bytes),
    };
    if (checkpoint.stage >= mission_count || (checkpoint.stage == 0 && checkpoint.moves != 0))
        return (Checkpoint){0};
    return checkpoint;
}

static bool write_slot(const char *path, Checkpoint checkpoint)
{
    unsigned char record[record_bytes];
    uint32_t words[] = {signature, checkpoint.generation, checkpoint.stage, checkpoint.moves};
    for (unsigned i = 0; i < record_words; ++i) {
        unsigned char *word = record + i * word_bytes;
        write_word(word, words[i]);
        write_word(word + record_words * word_bytes, ~words[i]);
    }

    FILE *file = fopen(path, "wb");
    if (!file)
        return false;
    size_t written = fwrite(record, 1, sizeof(record), file);
    int closed = fclose(file);
    return written == sizeof(record) && closed == 0;
}

bool checkpoint_restore(Mission *mission, const char *first_slot, const char *second_slot)
{
    Checkpoint first = read_slot(first_slot);
    Checkpoint second = read_slot(second_slot);
    Checkpoint latest = first.generation >= second.generation ? first : second;
    return latest.generation != 0 && mission_resume(mission, latest.stage, latest.moves);
}

bool checkpoint_save(const Mission *mission, const char *first_slot, const char *second_slot)
{
    Checkpoint first = read_slot(first_slot);
    Checkpoint second = read_slot(second_slot);
    bool first_is_older = first.generation <= second.generation;
    uint32_t generation = first_is_older ? second.generation : first.generation;
    if (generation == UINT32_MAX || mission->stage >= mission_count ||
        (mission->stage == 0 && mission->completed_moves != 0))
        return false;

    Checkpoint next = {generation + 1, mission->stage, mission->completed_moves};
    return write_slot(first_is_older ? first_slot : second_slot, next);
}
