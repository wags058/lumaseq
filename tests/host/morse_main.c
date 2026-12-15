#include "morse.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

static void tick(struct morse_player *p, uint64_t t, uint8_t mask)
{
    morse_step(p, t);
    assert(p->mask == mask);
}

static void test_timing(void)
{
    struct morse_player p;
    assert(morse_start(&p, 1, 100) == 0);
    assert(morse_enqueue(&p, (const uint8_t *)"SOS", 3) == 0);
    morse_finish(&p);
    tick(&p, 0, 4); tick(&p, 99, 4); tick(&p, 100, 0);
    tick(&p, 200, 4); tick(&p, 300, 0);
    tick(&p, 400, 4); tick(&p, 500, 0);
    tick(&p, 799, 0); tick(&p, 800, 1);
    tick(&p, 1099, 1); tick(&p, 1100, 0);
    tick(&p, 1200, 1); tick(&p, 1500, 0);
    tick(&p, 1600, 1); tick(&p, 1900, 0);
    tick(&p, 2200, 4); tick(&p, 2300, 0);
    tick(&p, 2400, 4); tick(&p, 2500, 0);
    tick(&p, 2600, 4); tick(&p, 2700, 0);
    tick(&p, 3000, 0);
    assert(!p.active && p.status == MORSE_COMPLETE && p.completed == 3);
}

static void test_word_gap_and_starvation(void)
{
    struct morse_player p;
    assert(morse_start(&p, 2, 100) == 0);
    assert(morse_enqueue(&p, (const uint8_t *)"E  E", 4) == 0);
    morse_finish(&p);
    tick(&p, 0, 4); tick(&p, 100, 0); tick(&p, 400, 0);
    tick(&p, 799, 0); tick(&p, 800, 4); tick(&p, 900, 0);
    tick(&p, 1200, 0);
    assert(p.status == MORSE_COMPLETE && p.completed == 4);
    assert(morse_start(&p, 3, 100) == 0);
    tick(&p, 0, 0);
    assert(p.status == MORSE_WAITING && morse_delay(&p, 0) == -1);
    assert(morse_enqueue(&p, (const uint8_t *)"T", 1) == 0);
    tick(&p, 5000, 1);
    morse_stop(&p);
    tick(&p, 6000, 0);
    assert(!p.active && p.status == MORSE_STOPPED);
}

static void test_validation_and_bounded_buffer(void)
{
    struct morse_player p;
    assert(morse_start(&p, 0, 100) == -EINVAL);
    assert(morse_start(&p, 1, 49) == -EINVAL);
    assert(morse_start(&p, 1, 1001) == -EINVAL);
    assert(morse_start(&p, 1, 50) == 0);
    assert(morse_enqueue(&p, (const uint8_t *)"Ex", 2) == -EINVAL);
    assert(p.accepted == 0 && p.count == 0);
    const uint8_t chunk[] = "EEEEEEEEEEEEEEE";
    for (int i = 0; i < 4; i++) {
        assert(morse_enqueue(&p, chunk, 15) == 0);
    }
    assert(morse_enqueue(&p, chunk, 15) == -ENOSPC);
    assert(p.accepted == 60 && morse_free(&p) == 4);
    morse_stop(&p);
    assert(morse_free(&p) == MORSE_CAPACITY);
}

static void test_long_stream_and_counter_wrap(void)
{
    struct morse_player p;
    assert(morse_start(&p, 10, 50) == 0);
    uint64_t now = 0;
    unsigned sent = 0;
    while (p.active) {
        if (sent < 10000 && morse_free(&p) > 0) {
            assert(morse_enqueue(&p, (const uint8_t *)"E", 1) == 0);
            sent++;
        }
        if (sent == 10000) {
            morse_finish(&p);
        }
        morse_step(&p, now);
        int64_t delay = morse_delay(&p, now);
        now += delay > 0 ? (uint64_t)delay : 1U;
    }
    assert(sent == 10000 && p.accepted == 10000 && p.completed == 10000);
    assert(p.status == MORSE_COMPLETE && p.mask == 0);
    assert(morse_start(&p, 11, 50) == 0);
    p.accepted = p.completed = UINT32_MAX;
    assert(morse_enqueue(&p, (const uint8_t *)"E", 1) == 0);
    morse_finish(&p);
    tick(&p, 0, 4); tick(&p, 50, 0); tick(&p, 200, 0);
    assert(p.accepted == 0 && p.completed == 0 && p.status == MORSE_COMPLETE);
}

int main(void)
{
    test_timing();
    test_word_gap_and_starvation();
    test_validation_and_bounded_buffer();
    test_long_stream_and_counter_wrap();
    puts("Morse timing, gaps, stop, validation, buffer, long stream and wrap passed");
    return 0;
}
