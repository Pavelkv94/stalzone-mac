#include <stdio.h>
#define RELAXED __ATOMIC_RELAXED
struct timing_bucket { uint64_t calls, sum, peak; };
static struct timing_bucket pending[KIND_COUNT];
static unsigned invalid_gpu;

void kk_record_duration(enum timing_kind kind, uint64_t ns)
{
   struct timing_bucket *b = &pending[kind];
   __atomic_fetch_add(&b->calls, 1, RELAXED);
   __atomic_fetch_add(&b->sum, ns, RELAXED);
   uint64_t old = __atomic_load_n(&b->peak, RELAXED);
   while (old < ns && !__atomic_compare_exchange_n(&b->peak, &old, ns, 1, RELAXED, RELAXED)) {}
}

static void record_feedback(const struct mtl_feedback_data *data)
{
   double delta = data->gpu_end - data->gpu_start;
   if (data->gpu_start > 0 && delta > 0 && delta < 3600)
      kk_record_duration(BATCH, (uint64_t)(delta * 1e9));
   else
      __atomic_fetch_add(&invalid_gpu, 1, RELAXED);
}

/* Caller holds the present stats mutex. The atomic fields are sampled
 * independently so a racing completion can straddle two adjacent intervals. */
static void sample_costs(unsigned n, uint64_t delta, int report)
{
   static const char *names[] = {"gpu", "sync", "query", "compile", "acquire"};
   static struct timing_bucket window[KIND_COUNT];
   static unsigned slow[KIND_COUNT], over16, over50, over100;
   over16 += delta > 16666667;
   over50 += delta > 50000000;
   over100 += delta > 100000000;
   if (!n || report) {
      unsigned bad = __atomic_exchange_n(&invalid_gpu, 0, RELAXED);
      if (report)
         fprintf(stderr, "KK-TIMING n=%u over16=%u over50=%u over100=%u invalid_gpu=%u\n",
                 n, over16, over50, over100, bad);
      over16 = over50 = over100 = 0;
   }
   for (unsigned i = 0; i < KIND_COUNT; ++i) {
      struct timing_bucket *w = &window[i];
      w->calls += __atomic_exchange_n(&pending[i].calls, 0, RELAXED);
      w->sum += __atomic_exchange_n(&pending[i].sum, 0, RELAXED);
      uint64_t peak = __atomic_exchange_n(&pending[i].peak, 0, RELAXED);
      if (peak > w->peak) w->peak = peak;
      slow[i] += delta > 50000000 && peak >= 10000000;
      if (report)
         fprintf(stderr, "KK-COST %s calls=%llu sum_ms=%.3f peak_ms=%.3f slow10=%u\n",
                 names[i], (unsigned long long)w->calls, w->sum / 1e6, w->peak / 1e6, slow[i]);
      if (!n || report) {
         *w = (struct timing_bucket){0};
         slow[i] = 0;
      }
   }
}
#undef RELAXED
