/* Only compiled by --flowvi. kk_lower_vs_vbo uses input rate, divisor,
 * format and binding. In this KK revision offset and stride are uploaded
 * in kk_cmd_draw.c at draw time, including the robustness bounds.
 * Only the shader-key copy can be normalized. Never change vk state. */
#include <pthread.h>
static pthread_once_t vi_once = PTHREAD_ONCE_INIT;
static bool vi_reuse, vi_audit;

static void
vi_config(void)
{
   const char *opt = getenv("KK_VI_REUSE");
   vi_reuse = opt && !strcmp(opt, "1");
   opt = getenv("KK_VI_AUDIT");
   vi_audit = opt && !strcmp(opt, "1");
   fprintf(stderr, "KK-VI reuse=%d audit=%d\n", vi_reuse, vi_audit);
}

/* Exact operation counts for short, isolated runs without a presentation. */
struct vi_scope {
   const char *name;
   uint64_t start;
};

static void
vi_finish(struct vi_scope *scope)
{
   if (scope->start)
      fprintf(stderr, "KK-VI %s ns=%llu\n", scope->name,
              (unsigned long long)(timing_now() - scope->start));
}

#define VI_TIMING(name) \
   pthread_once(&vi_once, vi_config); \
   struct vi_scope vi_timer __attribute__((cleanup(vi_finish))) = \
      {name, vi_audit ? timing_now() : 0}
