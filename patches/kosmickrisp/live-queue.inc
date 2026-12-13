/* Diagnostic modes. No app data is read or written. Poll the mode file
 * from the submission thread only and keep the per-draw path atomic. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

unsigned stalzone_kk_mode;
static unsigned stalzone_polls, stalzone_drains, stalzone_timeouts;

static void
stalzone_poll_mode(void)
{
   static uint64_t next;
   struct timespec ts;
   clock_gettime(CLOCK_MONOTONIC, &ts);
   uint64_t now = (uint64_t)ts.tv_sec * 1000000000ull + ts.tv_nsec;
   uint64_t expected = __atomic_load_n(&next, __ATOMIC_RELAXED);
   if (now < expected ||
       !__atomic_compare_exchange_n(&next, &expected, now + 250000000ull,
                                    0, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
      return;
   const char *path = getenv("STALZONE_KK_MODE_FILE");
   if (!path)
      return;
   FILE *fp = fopen(path, "r");
   if (!fp)
      return;
   char name[16] = {0};
   int ok = fscanf(fp, "%15s", name);
   fclose(fp);
   if (ok != 1)
      return;
   unsigned mode;
   if (!strcmp(name, "baseline")) mode = 0;
   else if (!strcmp(name, "wait")) mode = 1;
   else if (!strcmp(name, "refresh")) mode = 2;
   else if (!strcmp(name, "both")) mode = 3;
   else return;
   unsigned old = __atomic_exchange_n(&stalzone_kk_mode, mode, __ATOMIC_RELAXED);
   if (old != mode || __atomic_fetch_add(&stalzone_polls, 1, __ATOMIC_RELAXED) % 80 == 0) {
      fprintf(stderr, "KK-LIVE mode=%s waits=%u timeouts=%u\n", name,
              __atomic_load_n(&stalzone_drains, __ATOMIC_RELAXED),
              __atomic_load_n(&stalzone_timeouts, __ATOMIC_RELAXED));
      __atomic_store_n(&stalzone_polls, 1, __ATOMIC_RELAXED);
   }
}

/* Bounded wait for Metal completion callbacks. Do not hold the submission
 * lock here: other submissions may be needed to signal a semaphore. */
static void
stalzone_drain(struct kk_queue *queue)
{
   if (!(__atomic_load_n(&stalzone_kk_mode, __ATOMIC_RELAXED) & 1u))
      return;
   struct timespec until;
   clock_gettime(CLOCK_REALTIME, &until);
   until.tv_nsec += 50000000;
   if (until.tv_nsec >= 1000000000) {
      until.tv_sec++;
      until.tv_nsec -= 1000000000;
   }
   mtx_lock(&queue->mutex);
   if (queue->work_in_flight) {
      unsigned n = __atomic_add_fetch(&stalzone_drains, 1, __ATOMIC_RELAXED);
      while (queue->work_in_flight) {
         if (cnd_timedwait(&queue->cond, &queue->mutex, &until) != thrd_success) {
            __atomic_add_fetch(&stalzone_timeouts, 1, __ATOMIC_RELAXED);
            break;
         }
      }
      if (n == 1 || n == 128)
         fprintf(stderr, "KK-LIVE waits=%u timeouts=%u\n", n,
                 __atomic_load_n(&stalzone_timeouts, __ATOMIC_RELAXED));
   }
   mtx_unlock(&queue->mutex);
}
