#ifndef LUMASEQ_HOST_ZTEST_ADAPTER_H
#define LUMASEQ_HOST_ZTEST_ADAPTER_H

/* Reuse the portable timing assertions on a host; this does not emulate Zephyr. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <string.h>
#define ZTEST_SUITE(...)
#define ZTEST(suite, name) void suite##_##name(void)
#define zassert_ok(value, ...) assert((value) == 0)
#define zassert_true(value, ...) assert(value)
#define zassert_false(value, ...) assert(!(value))
#define zassert_equal(a, b, ...) assert((a) == (b))
#define zassert_mem_equal(a, b, size, ...) assert(memcmp((a), (b), (size)) == 0)

#endif
