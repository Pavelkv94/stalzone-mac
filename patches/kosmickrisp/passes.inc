/* --flowpass: counters for render/compute encoders and render pass splits, reported with KK-TIMING.
 * Per kind, up to 8 distinct callers (driver code offsets) with counts. */
#include <dlfcn.h>
#include <stdio.h>
#include "passes.h"

#define PASS_CALLERS 8
static uint64_t pass_counts[PASS_KIND_COUNT];
static struct { uintptr_t addr; uint64_t count; } pass_callers[PASS_KIND_COUNT][PASS_CALLERS];

void
stalzone_pass_hit(enum stalzone_pass_kind kind, void *caller)
{
   __atomic_fetch_add(&pass_counts[kind], 1, __ATOMIC_RELAXED);
   if (!caller)
      return;
   uintptr_t a = (uintptr_t)caller;
   for (unsigned i = 0; i < PASS_CALLERS; i++) {
      uintptr_t cur = __atomic_load_n(&pass_callers[kind][i].addr, __ATOMIC_RELAXED);
      if (cur == 0) {
         uintptr_t expected = 0;
         if (!__atomic_compare_exchange_n(&pass_callers[kind][i].addr, &expected, a, 0,
                                          __ATOMIC_RELAXED, __ATOMIC_RELAXED))
            cur = expected;
         else
            cur = a;
      }
      if (cur == a) {
         __atomic_fetch_add(&pass_callers[kind][i].count, 1, __ATOMIC_RELAXED);
         return;
      }
   }
}

void
stalzone_passes_report(unsigned frames)
{
   static const char *names[PASS_KIND_COUNT] = {
      "render", "compute", "split_compute", "split_barrier", "barrier_intra", "draw", "unroll",
      "u_fan", "u_index8", "u_index_promote", "u_robust", "u_restart", "u_flat",
      "u_tris", "u_strip", "u_other_prim", "u_nonindexed", "u_idx16", "u_idx32"};
   uint64_t c[PASS_KIND_COUNT];
   for (unsigned k = 0; k < PASS_KIND_COUNT; k++)
      c[k] = __atomic_exchange_n(&pass_counts[k], 0, __ATOMIC_RELAXED);
   fprintf(stderr, "KK-PASS frames=%u render=%llu compute=%llu split_compute=%llu split_barrier=%llu barrier_intra=%llu draw=%llu unroll=%llu\n",
           frames, (unsigned long long)c[0], (unsigned long long)c[1], (unsigned long long)c[2],
           (unsigned long long)c[3], (unsigned long long)c[4], (unsigned long long)c[5],
           (unsigned long long)c[6]);
   fprintf(stderr, "KK-PASS-UNROLL fan=%llu index8=%llu index_promote=%llu robust=%llu restart=%llu flat=%llu tris=%llu strip=%llu other_prim=%llu nonindexed=%llu idx16=%llu idx32=%llu\n",
           (unsigned long long)c[7], (unsigned long long)c[8], (unsigned long long)c[9], (unsigned long long)c[10],
           (unsigned long long)c[11], (unsigned long long)c[12], (unsigned long long)c[13], (unsigned long long)c[14],
           (unsigned long long)c[15], (unsigned long long)c[16], (unsigned long long)c[17], (unsigned long long)c[18]);
   /* Callers: cumulative, printed every 30th report (about once a minute). */
   static unsigned reports;
   if (++reports % 30 != 1)
      return;
   Dl_info info;
   uintptr_t base = dladdr((void *)stalzone_passes_report, &info) ? (uintptr_t)info.dli_fbase : 0;
   for (unsigned k = 0; k < PASS_KIND_COUNT; k++)
      for (unsigned i = 0; i < PASS_CALLERS; i++) {
         uintptr_t a = __atomic_load_n(&pass_callers[k][i].addr, __ATOMIC_RELAXED);
         if (!a)
            break;
         fprintf(stderr, "KK-PASS-CALLER %s +0x%llx count=%llu\n", names[k],
                 (unsigned long long)(a - base),
                 (unsigned long long)__atomic_load_n(&pass_callers[k][i].count, __ATOMIC_RELAXED));
      }
}
