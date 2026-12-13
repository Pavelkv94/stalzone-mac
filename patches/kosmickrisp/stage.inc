/* Separate --flowstage build. Only the two independent library requests
 * for a newly compiled shader may run together. No extra work on restore.
 * Keep the original precision, device, ownership, and PSO dependencies. */
#include <dispatch/dispatch.h>
#include <pthread.h>

static pthread_once_t stage_once = PTHREAD_ONCE_INIT;
static bool stage_parallel, stage_trace;

static void
stage_config(void)
{
   const char *opt = getenv("KK_PARALLEL_LIBS");
   stage_parallel = opt && !strcmp(opt, "1");
   opt = getenv("KK_STAGE_TRACE");
   stage_trace = opt && !strcmp(opt, "1");
   fprintf(stderr, "KK-STAGE parallel=%d trace=%d\n", stage_parallel, stage_trace);
}

struct stage_scope {
   struct stage_scope *parent;
   bool compile;
   uint64_t start, vs_ns, fs_ns, libs_ns, pso_ns;
};
static _Thread_local struct stage_scope *stage_current;

static void
stage_finish(struct stage_scope *s)
{
   stage_current = s->parent;
   if (stage_trace) {
      fprintf(stderr, "KK-STAGE path=%s total_us=%llu vs_us=%llu fs_us=%llu libs_us=%llu pso_us=%llu\n",
              s->compile ? "compile" : "restore",
              (unsigned long long)((timing_now() - s->start) / 1000),
              (unsigned long long)(s->vs_ns / 1000),
              (unsigned long long)(s->fs_ns / 1000),
              (unsigned long long)(s->libs_ns / 1000),
              (unsigned long long)(s->pso_ns / 1000));
   }
}

#define STAGE_SCOPE(fresh) \
   pthread_once(&stage_once, stage_config); \
   struct stage_scope stage_entry __attribute__((cleanup(stage_finish))) = \
      { .parent = stage_current, .compile = fresh, .start = timer.start }; \
   stage_current = &stage_entry

struct stage_request {
   mtl_compiler *compiler;
   const char *code;
   enum mtl_language_version version;
   mtl_library *result;
   uint64_t elapsed;
};

static void
stage_create(void *ctx, size_t i)
{
   struct stage_request *r = (struct stage_request *)ctx + i;
   uint64_t start = timing_now();
   r->result = mtl_new_library(r->compiler, r->code, r->version,
                               i ? MTL_MATH_MODE_FAST : MTL_MATH_MODE_SAFE,
                               i ? MTL_MATH_FLOATING_POINT_FUNCTIONS_FAST :
                                   MTL_MATH_FLOATING_POINT_FUNCTIONS_PRECISE);
   r->elapsed = timing_now() - start;
}
