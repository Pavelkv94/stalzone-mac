/* CPU submission cadence, not scanout times. One sample per drawable.
 * No per-draw instrumentation, no command-buffer waits. */
#include <stdio.h>
#include <time.h>
#include <pthread.h>
#include <stdlib.h>

static int
compare_interval(const void *a, const void *b)
{
   uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
   return (x > y) - (x < y);
}

static void
measure_present(const struct kk_queue *queue)
{
   static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
   static const struct kk_queue *owner;
   static unsigned n, over_33;
   static uint64_t last, sum, intervals[512];
   struct timespec ts;
   pthread_mutex_lock(&lock);
   clock_gettime(CLOCK_MONOTONIC, &ts);
   uint64_t now = (uint64_t)ts.tv_sec * 1000000000ull + ts.tv_nsec;
   if (queue != owner) {
      owner = queue;
      last = now;
      n = over_33 = sum = 0;
      fprintf(stderr, "KK-PERF sampling=drawable\n");
   } else {
      uint64_t delta = now - last;
      last = now;
      intervals[n++] = delta;
      sum += delta;
      over_33 += delta > 33333333ull;
      if (sum >= 2000000000ull || n == 512) {
         qsort(intervals, n, sizeof(intervals[0]), compare_interval);
         fprintf(stderr, "KK-PERF n=%u fps=%.1f p50_ms=%.2f p95_ms=%.2f max_ms=%.2f over33=%u\n",
                 n, n * 1e9 / (sum ? sum : 1), intervals[(n - 1)/2] / 1e6,
                 intervals[(95*n - 1)/100] / 1e6, intervals[n-1] / 1e6, over_33);
         n = over_33 = sum = 0;
      }
   }
   pthread_mutex_unlock(&lock);
}
