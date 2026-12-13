/* Timings are attributed to the interval in which the operation finished.
 * They can overlap across threads and GPU batches. Never add them as frame time. */
#include <stdint.h>
#include <time.h>
enum timing_kind { BATCH, SYNC_WAIT, QUERY_WAIT, COMPILE, ACQUIRE, KIND_COUNT };
void kk_record_duration(enum timing_kind kind, uint64_t ns);

static inline uint64_t timing_now(void)
{
   struct timespec ts;
   clock_gettime(CLOCK_MONOTONIC, &ts);
   return (uint64_t)ts.tv_sec * 1000000000ull + ts.tv_nsec;
}

struct timing_scope { enum timing_kind kind; uint64_t start; };
static inline void timing_end(struct timing_scope *scope)
{
   kk_record_duration(scope->kind, timing_now() - scope->start);
}
/* Clang cleanup covers early returns without changing their control flow. */
#define TIME_SCOPE(k) struct timing_scope timer __attribute__((cleanup(timing_end))) = { k, timing_now() }
