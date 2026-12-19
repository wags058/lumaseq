#ifndef LUMASEQ_MORSE_H
#define LUMASEQ_MORSE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MORSE_CAPACITY 64U
#define MORSE_CHUNK_SIZE 15U
#define MORSE_MIN_UNIT_MS 50U
#define MORSE_MAX_UNIT_MS 1000U

enum morse_status {
    MORSE_IDLE,
    MORSE_PLAYING,
    MORSE_WAITING,
    MORSE_COMPLETE,
    MORSE_STOPPED,
    MORSE_ERROR
};

struct morse_player {
    uint32_t run_id;
    uint32_t accepted;
    uint32_t completed;
    uint16_t unit_ms;
    uint8_t mask;
    uint8_t status;
    uint8_t phase;
    uint8_t head;
    uint8_t count;
    uint8_t symbol;
    bool active;
    bool finished;
    bool emitted;
    bool word_gap;
    uint64_t deadline;
    const char *code;
    char queue[MORSE_CAPACITY];
};

bool morse_supported(uint8_t character);
int morse_start(struct morse_player *player, uint32_t run_id, uint16_t unit_ms);
int morse_enqueue(struct morse_player *player, const uint8_t *data, size_t length);
void morse_finish(struct morse_player *player);
void morse_stop(struct morse_player *player);
void morse_step(struct morse_player *player, uint64_t now_ms);
/* -1 means wait for input; otherwise milliseconds to the next GPIO edge. */
int64_t morse_delay(const struct morse_player *player, uint64_t now_ms);
uint8_t morse_free(const struct morse_player *player);

#endif
