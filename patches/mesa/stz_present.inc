/* Per-presenter trace. Keep the output independent of EXBO redirecting stderr.
 * Only timings, counters, flags and static function names. No GL arguments.
 * Windows process termination closes the handle. No flush-to-disk barrier. */
#include "util/stz_trace.h"
#include <inttypes.h>
#include <stdio.h>

/* Cumulative process counters across Gallium workers, unlike frame timings. */
extern volatile LONG stz_rtasm_allocs;
extern volatile LONG stz_rtasm_frees;

struct stz_report {
   HANDLE file, summary;
   uint64_t prev, last_write, start, overhead, frames;
   uint64_t swap, swap_wait, sync, syncs;
   unsigned used, sequence;
   char buf[8192];
};
static __thread struct stz_report stz;

static void
stz_top(char *out, size_t size, double scale)
{
   struct stz_caller *items = stz_callers();
   out[0] = 0;
   for (unsigned rank = 0; rank < 6; rank++) {
      struct stz_caller *best = NULL;
      for (unsigned j = 0; j < STZ_CALLERS && items[j].name; j++)
         if (items[j].count && (!best || items[j].wait + items[j].exec > best->wait + best->exec))
            best = &items[j];
      if (!best)
         break;
      size_t used = strlen(out);
      snprintf(out + used, size - used, " %.80s=%.1f/%.2f+%.2f", best->name,
               (double)best->count / stz.frames, best->wait * scale, best->exec * scale);
      best->count = 0;
   }
   memset(items, 0, sizeof(*items) * STZ_CALLERS);
}

static void
stz_open(uint64_t stamp)
{
   char path[128];
   snprintf(path, sizeof(path), "C:\\stalzone-metrics\\frames-%" PRIu64 "-%lu-%lu.csv",
            stamp, (unsigned long)GetCurrentProcessId(), (unsigned long)GetCurrentThreadId());
   stz.file = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                          CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
   if (stz.file == INVALID_HANDLE_VALUE) {
      fputs("MESA-STAT trace_open_failed\n", stderr);
      return;
   }
   /* The launcher may redirect Windows stderr. Keep the aggregate profile
    * next to the frame trace as well, so all six callers are available. */
   memcpy(path + strlen(path) - 4, ".log", 5);
   stz.summary = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                            CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
   static const char header[] =
      "epoch_ms,mono_us,frame_us,before_us,swap_us,interval,swap_wait_us,glthread_us,"
      "tc_wait_us,tc_exec_us,tc_swap_us,queue_us,query_us,fence_us,map_us,max_gap_us,"
      "caller,peak_sync_us,syncs,batches,queries,fences,maps,log_us,"
      "gl_sampled,gl_calls,gl_us,outside_us,gl_max_us,gl_max_fn,gap_max_us,gap_after,"
      "gap_before,pipe_flush_us,pipe_flush_calls,pipe_flush_max_us,pipe_flush_flags,"
      "max_gap_start_us,max_gap_end_us,rtasm_allocs,rtasm_frees\n";
   memcpy(stz.buf, header, sizeof(header) - 1);
   stz.used = sizeof(header) - 1;
}

static void
stz_flush(uint64_t now)
{
   DWORD written;
   if (!WriteFile(stz.file, stz.buf, stz.used, &written, NULL) || written != stz.used) {
      CloseHandle(stz.file);
      stz.file = INVALID_HANDLE_VALUE;
      fputs("MESA-STAT trace_write_failed\n", stderr);
   }
   stz.used = 0;
   stz.last_write = now;
}

static void
stz_present(struct stz_frame *f, uint64_t entry, uint64_t end)
{
   FILETIME ft;
   GetSystemTimeAsFileTime(&ft);
   uint64_t stamp = (((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime)
                    / 10000 - 11644473600000ull;
   if (!stz.prev) {
      stz_open(stamp);
      memset(stz_callers(), 0, sizeof(struct stz_caller) * STZ_CALLERS);
      stz.start = end;
   } else {
      uint64_t delta = end - stz.prev;
      uint64_t swap = end - entry;
      if (stz.file != INVALID_HANDLE_VALUE) {
         char row[1280];
         uint64_t outside = f->gl_sampled ? entry - stz.prev - stz.overhead - f->gl_total : 0;
         /* Use the same time origin as frame_us and preserve the original
          * truncated max_gap_us exactly. Sub-microsecond gaps report 0,0. */
         uint64_t gap_us = f->max_gap / 1000;
         uint64_t gap_start_us = gap_us ? f->max_gap_start / 1000 - stz.prev / 1000 : 0;
         /* Difference of rounded endpoints keeps frame = before + swap exact. */
         int len = snprintf(row, sizeof(row),
            "%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%d,"
            "%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ","
            "%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ","
            "%.80s,%" PRIu64 ",%u,%u,%u,%u,%u,%" PRIu64 ","
            "%u,%u,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%.80s,%" PRIu64 ",%.80s,%.80s,"
            "%" PRIu64 ",%u,%" PRIu64 ",%u,%" PRIu64 ",%" PRIu64 ",%u,%u\n",
            stamp, end / 1000, end / 1000 - stz.prev / 1000,
            entry / 1000 - stz.prev / 1000, end / 1000 - entry / 1000,
            f->interval, f->swap_wait / 1000, f->glthread / 1000, f->wait / 1000,
            f->exec / 1000, f->swap_sync / 1000, f->queue / 1000, f->query / 1000,
            f->fence / 1000, f->map / 1000, gap_us,
            f->caller ? f->caller : "none", f->longest_sync / 1000, f->syncs,
            f->batches, f->queries, f->fences, f->maps, stz.overhead / 1000,
            f->gl_sampled, f->gl_calls, f->gl_total / 1000, outside / 1000, f->gl_max / 1000,
            f->gl_max_fn ? f->gl_max_fn : "none", f->gap_max / 1000,
            f->gap_after ? f->gap_after : "none", f->gap_before ? f->gap_before : "none",
            f->pipe_flush / 1000, f->pipe_flush_calls, f->pipe_flush_max / 1000,
            f->pipe_flush_flags, gap_start_us, gap_start_us + gap_us,
            (unsigned)__atomic_load_n(&stz_rtasm_allocs, __ATOMIC_RELAXED),
            (unsigned)__atomic_load_n(&stz_rtasm_frees, __ATOMIC_RELAXED));
         if (len > 0 && (size_t)len < sizeof(row)) {
            memcpy(stz.buf + stz.used, row, len);
            stz.used += len;
         }
         if (stz.used + sizeof(row) > sizeof(stz.buf) ||
             end - stz.last_write >= 250000000 || delta > 50000000)
            stz_flush(end);
      }

      stz.frames++;
      stz.swap += swap;
      stz.swap_wait += f->swap_wait;
      stz.sync += f->wait + f->exec;
      stz.syncs += f->syncs;
      if (end - stz.start >= 2000000000ull) {
         double scale = 1e-6 / stz.frames;
         /* A single write avoids mixing fields with Unix-side Metal events. */
         char summary[1280], top[940];
         stz_top(top, sizeof(top), scale);
         int len = snprintf(summary, sizeof(summary),
                 "MESA-STAT frames=%" PRIu64 " frame_ms=%.2f swap_ms=%.2f "
                 "swap_wait_ms=%.2f sync_ms=%.2f syncs=%.1f "
                 "top(count/wait+exec ms per frame):%s trace=%d\n",
                 stz.frames, (end - stz.start) * scale, stz.swap * scale,
                 stz.swap_wait * scale, stz.sync * scale, (double)stz.syncs / stz.frames,
                 top, stz.file != INVALID_HANDLE_VALUE);
         if (len > 0 && (size_t)len < sizeof(summary)) {
            if (stz.summary && stz.summary != INVALID_HANDLE_VALUE) {
               char stamped[1344];
               int bytes = snprintf(stamped, sizeof(stamped), "%" PRIu64 " %s", stamp, summary);
               DWORD written;
               if (bytes > 0 && (size_t)bytes < sizeof(stamped) &&
                   (!WriteFile(stz.summary, stamped, bytes, &written, NULL) || written != (DWORD)bytes)) {
                  CloseHandle(stz.summary);
                  stz.summary = INVALID_HANDLE_VALUE;
               }
            }
            fwrite(summary, 1, len, stderr);
            fflush(stderr);
         }
         stz.start = end;
         stz.frames = stz.swap = stz.swap_wait = stz.sync = stz.syncs = 0;
      }
   }
   stz.prev = end;
   unsigned stride = stz_gl_stride();
   *f = (struct stz_frame){ .interval = -2, .last_event = end,
                            .gl_sampled = stride && stz.sequence++ % stride == 0,
                            .gl_name = "SwapBuffers" };
   f->gl_last = os_time_get_nano();
   stz.overhead = f->gl_last - end;
}
