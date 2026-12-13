/* Only for the local WGL+Zink build. Totals belong to the calling thread.
 * The render thread can block in the worker, not vice versa. Never combine
 * the loader's counters with those of the thread calling SwapBuffers. */
#ifndef STZ_TRACE_H
#define STZ_TRACE_H
#include "util/os_time.h"
#include "util/u_debug.h"

struct stz_frame {
   uint64_t wait, exec, queue, query, fence, map;
   uint64_t swap_wait, glthread, swap_sync;
   uint64_t longest_sync, last_event, max_gap, max_gap_start;
   const char *caller;
   unsigned syncs, batches, queries, fences, maps;
   int interval;
   uint64_t pipe_flush, pipe_flush_max;
   unsigned pipe_flush_calls, pipe_flush_flags;
   unsigned gl_sampled, gl_depth, gl_calls;
   uint64_t gl_start, gl_last, gl_total, gl_max, gap_max;
   const char *gl_name, *gl_max_fn, *gap_after, *gap_before;
};

struct stz_frame *stz_get_frame(void);
struct gl_context;
bool stz_init_gl_trace(struct gl_context *ctx);
unsigned stz_gl_stride(void);
struct stz_frame *stz_gl_enter(const char *name);
void stz_gl_leave(struct stz_frame *f);

/* Bound the gaps with the names of the previous and following entry points.
 * The first gap begins after the previous row was written. */
static inline void
stz_gl_gap(struct stz_frame *f, uint64_t now, const char *next)
{
   if (now - f->gl_last > f->gap_max) {
      f->gap_max = now - f->gl_last;
      f->gap_after = f->gl_name;
      f->gap_before = next;
   }
}

/* Preserve the per-caller MESA-STAT summary from the 0003 build, but keep
 * the counters local to each presenting thread. Last bucket = overflow. */
#define STZ_CALLERS 32
struct stz_caller {
   const char *name;
   uint64_t wait, exec, count;
};
struct stz_caller *stz_callers(void);

static inline void
stz_add_caller(const char *name, uint64_t wait, uint64_t exec)
{
   struct stz_caller *items = stz_callers();
   unsigned i = 0;
   while (i < STZ_CALLERS - 1 && items[i].name && items[i].name != name)
      i++;
   items[i].name = i == STZ_CALLERS - 1 ? "other" : name;
   items[i].count++;
   items[i].wait += wait;
   items[i].exec += exec;
}

/* Bounds a gap between instrumented calls on this thread. Other, unmeasured
 * GL calls can occur in a gap. It is not a measurement of idle time. */
static inline uint64_t
stz_begin(struct stz_frame *frame)
{
   if (!frame)
      return 0;
   uint64_t now = os_time_get_nano();
   if (frame->last_event && now - frame->last_event > frame->max_gap) {
      frame->max_gap = now - frame->last_event;
      frame->max_gap_start = frame->last_event;
   }
   frame->last_event = now;
   return now;
}

static inline uint64_t
stz_elapsed(struct stz_frame *frame, uint64_t start)
{
   frame->last_event = os_time_get_nano();
   return frame->last_event - start;
}
#endif
