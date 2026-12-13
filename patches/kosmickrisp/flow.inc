/* Diagnostic only. Pending means Metal feedback has not arrived yet.
 * Counters are process-wide. The producer of a signal need not be the
 * waiting thread. Do not equate aggregate wait duration with CPU idle. */
_Thread_local enum flow_caller flow_source;
_Thread_local unsigned flow_submitter;
unsigned flow_pending;
struct flow_row {
   uint64_t calls, timeout, ns, peak, long5, sem, fence, idle, latest, submitter, busy;
};
static struct flow_row flow_rows[3];
static uint64_t commits, overlap;
#define ADD(x, n) __atomic_fetch_add(&(x), (n), __ATOMIC_RELAXED)
#define TAKE(x) ((unsigned long long)__atomic_exchange_n(&(x), 0, __ATOMIC_RELAXED))
void flow_start(void)
{
   if (ADD(flow_pending, 1)) ADD(overlap, 1);
   ADD(commits, 1);
}
void flow_done(void)
{
   __atomic_fetch_sub(&flow_pending, 1, __ATOMIC_RELAXED);
}
void flow_wait(unsigned kind, int complete, unsigned outstanding, int latest,
               uint64_t elapsed)
{
   struct flow_row *r = flow_rows + kind;
   ADD(r->calls, 1);
   if (!complete) ADD(r->timeout, 1);
   ADD(r->ns, elapsed);
   uint64_t peak = __atomic_load_n(&r->peak, __ATOMIC_RELAXED);
   while (peak < elapsed && !__atomic_compare_exchange_n(&r->peak, &peak, elapsed,
                                                        1, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
   if (elapsed < 5000000) return;
   ADD(r->long5, 1);
   if (flow_source == FLOW_SEM) ADD(r->sem, 1);
   if (flow_source == FLOW_FENCE) ADD(r->fence, 1);
   if (flow_source == FLOW_IDLE) ADD(r->idle, 1);
   if (flow_submitter) ADD(r->submitter, 1);
   if (outstanding) ADD(r->busy, 1);
   if (latest) ADD(r->latest, 1);
}
void flow_report(int report)
{
   static const char *names[] = {"poll", "finite", "infinite"};
   unsigned long long total = TAKE(commits), prev = TAKE(overlap);
   if (report)
      fprintf(stderr, "KK-PIPE commits=%llu prior_pending=%llu\n", total, prev);
   for (unsigned i = 0; i < 3; i++) {
      struct flow_row *r = &flow_rows[i];
      unsigned long long calls = TAKE(r->calls), timeout = TAKE(r->timeout);
      unsigned long long ns = TAKE(r->ns), peak = TAKE(r->peak), slow = TAKE(r->long5);
      unsigned long long sem = TAKE(r->sem), fence = TAKE(r->fence), idle = TAKE(r->idle);
      unsigned long long last = TAKE(r->latest), sub = TAKE(r->submitter), busy = TAKE(r->busy);
      if (report)
         fprintf(stderr, "KK-FLOW %s calls=%llu timeout=%llu sum_ms=%.3f peak_ms=%.3f long5=%llu sem=%llu fence=%llu idle=%llu latest=%llu submitter=%llu pending=%llu\n",
                 names[i], calls, timeout, ns / 1e6, peak / 1e6, slow, sem, fence, idle, last, sub, busy);
   }
}
#undef TAKE
#undef ADD
