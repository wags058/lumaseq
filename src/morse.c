#include "morse.h"
#include <errno.h>
#include <string.h>

enum { READY, MARK, GAP };

static const char *morse_code(uint8_t character)
{
    static const char *const letters[] = {".-",   "-...", "-.-.", "-..",  ".",    "..-.", "--.",
                                          "....", "..",   ".---", "-.-",  ".-..", "--",   "-.",
                                          "---",  ".--.", "--.-", ".-.",  "...",  "-",    "..-",
                                          "...-", ".--",  "-..-", "-.--", "--.."};
    static const char *const digits[] = {"-----", ".----", "..---", "...--", "....-",
                                         ".....", "-....", "--...", "---..", "----."};
    if (character >= 'A' && character <= 'Z') {
        return letters[character - 'A'];
    }
    if (character >= '0' && character <= '9') {
        return digits[character - '0'];
    }
    switch (character) {
    case '.':
        return ".-.-.-";
    case ',':
        return "--..--";
    case '?':
        return "..--..";
    case '\'':
        return ".----.";
    case '!':
        return "-.-.--";
    case '/':
        return "-..-.";
    case '(':
        return "-.--.";
    case ')':
        return "-.--.-";
    case '&':
        return ".-...";
    case ':':
        return "---...";
    case ';':
        return "-.-.-.";
    case '=':
        return "-...-";
    case '+':
        return ".-.-.";
    case '-':
        return "-....-";
    case '_':
        return "..--.-";
    case '"':
        return ".-..-.";
    case '$':
        return "...-..-";
    case '@':
        return ".--.-.";
    default:
        return NULL;
    }
}

bool morse_supported(uint8_t character)
{
    return character == ' ' || morse_code(character) != NULL;
}

uint8_t morse_free(const struct morse_player *player)
{
    return MORSE_CAPACITY - player->count;
}

int morse_start(struct morse_player *player, uint32_t run_id, uint16_t unit_ms)
{
    if (run_id == 0U || unit_ms < MORSE_MIN_UNIT_MS || unit_ms > MORSE_MAX_UNIT_MS) {
        return -EINVAL;
    }
    *player = (struct morse_player){
        .run_id = run_id, .unit_ms = unit_ms, .active = true, .status = MORSE_WAITING};
    return 0;
}

int morse_enqueue(struct morse_player *player, const uint8_t *data, size_t length)
{
    if (data == NULL || length == 0U || length > MORSE_CHUNK_SIZE || !player->active ||
        player->finished) {
        return -EINVAL;
    }
    if (length > morse_free(player)) {
        return -ENOSPC;
    }
    /* Reject an entire invalid chunk before changing any counters or data. */
    for (size_t i = 0; i < length; i++) {
        if (!morse_supported(data[i])) {
            return -EINVAL;
        }
    }
    for (size_t i = 0; i < length; i++) {
        player->queue[(player->head + player->count) % MORSE_CAPACITY] = (char)data[i];
        player->count++;
    }
    player->accepted += (uint32_t)length;
    return 0;
}

void morse_finish(struct morse_player *player)
{
    player->finished = true;
}

void morse_stop(struct morse_player *player)
{
    player->active = false;
    player->count = 0U;
    player->mask = 0U;
    player->phase = READY;
    player->code = NULL;
    player->status = MORSE_STOPPED;
}

static void start_mark(struct morse_player *player, uint64_t now)
{
    bool dash = player->code[player->symbol] == '-';
    player->mask = dash ? 0x01U : 0x04U; /* LED0 dash; LED2 dot */
    player->deadline = now + player->unit_ms * (dash ? 3U : 1U);
    player->phase = MARK;
    player->status = MORSE_PLAYING;
    player->emitted = true;
    player->word_gap = false;
}

void morse_step(struct morse_player *player, uint64_t now)
{
    if (!player->active) {
        return;
    }
    if (player->phase != READY && now < player->deadline) {
        return;
    }
    if (player->phase == MARK) {
        player->mask = 0U;
        if (player->code[player->symbol + 1U] != '\0') {
            player->symbol++;
            player->deadline = now + player->unit_ms;
        } else {
            player->completed++;
            player->code = NULL;
            player->deadline = now + 3U * player->unit_ms;
        }
        player->phase = GAP;
        return;
    }
    if (player->phase == GAP && player->code != NULL) {
        start_mark(player, now);
        return;
    }
    player->phase = READY;
    while (player->count != 0U) {
        uint8_t character = (uint8_t)player->queue[player->head];
        player->head = (player->head + 1U) % MORSE_CAPACITY;
        player->count--;
        if (character == ' ') {
            player->completed++;
            if (player->emitted && !player->word_gap) {
                /* Three units already elapsed after the previous letter. */
                player->deadline = now + 4U * player->unit_ms;
                player->word_gap = true;
                player->phase = GAP;
                return;
            }
            continue;
        }
        player->code = morse_code(character);
        player->symbol = 0U;
        start_mark(player, now);
        return;
    }
    if (player->finished) {
        player->active = false;
        player->status = MORSE_COMPLETE;
    } else {
        player->status = MORSE_WAITING;
    }
}

int64_t morse_delay(const struct morse_player *player, uint64_t now)
{
    if (!player->active) {
        return -1;
    }
    if (player->phase == READY) {
        return player->count != 0U || player->finished ? 0 : -1;
    }
    return player->deadline > now ? (int64_t)(player->deadline - now) : 0;
}
