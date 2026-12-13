/* Reuse identical vertex or fragment MSL across pipeline variants.
 * Entries own one retain. Callers always receive a separate retain.
 * Never hold this lock while compiling or waiting on the Metal compiler. */
#include "util/hash_table.h"
#include <pthread.h>
#include <time.h>
#include <stdio.h>

struct cached_library {
   struct kk_device *device;
   enum mtl_language_version version;
   enum mtl_math_mode mode;
   enum mtl_math_floating_point_functions functions;
   uint32_t hash;
   char *source;
   mtl_library *library;
};
static struct cached_library libraries[128];
static unsigned cursor;
static pthread_mutex_t library_lock = PTHREAD_MUTEX_INITIALIZER;
static uint64_t hits, misses, compile_ns;

static void
drop_library(struct cached_library *e)
{
   if (e->library) {
      mtl_release(e->library);
      free(e->source);
      *e = (struct cached_library){0};
   }
}

void kk_clear_library_cache(struct kk_device *dev);
void
kk_clear_library_cache(struct kk_device *dev)
{
   pthread_mutex_lock(&library_lock);
   for (unsigned i = 0; i < ARRAY_SIZE(libraries); i++)
      if (libraries[i].device == dev)
         drop_library(&libraries[i]);
   pthread_mutex_unlock(&library_lock);
}

static mtl_library *
cached_library(struct kk_device *dev, const char *src,
               enum mtl_language_version version, enum mtl_math_mode mode,
               enum mtl_math_floating_point_functions functions)
{
   uint32_t hash = _mesa_hash_string(src);
   pthread_mutex_lock(&library_lock);
   for (unsigned i = 0; i < ARRAY_SIZE(libraries); i++) {
      const struct cached_library *e = &libraries[i];
      if (e->device == dev && e->hash == hash && e->version == version &&
          e->mode == mode && e->functions == functions && !strcmp(src, e->source)) {
         mtl_library *lib = mtl_retain(e->library);
         hits++;
         pthread_mutex_unlock(&library_lock);
         return lib;
      }
   }
   pthread_mutex_unlock(&library_lock);
   struct timespec begin, end;
   clock_gettime(CLOCK_MONOTONIC, &begin);
   mtl_library *lib = mtl_new_library(dev->mtl_compiler_handle, src, version, mode, functions);
   clock_gettime(CLOCK_MONOTONIC, &end);
   if (!lib) return NULL;
   char *copy = strlen(src) <= 256 * 1024 ? strdup(src) : NULL;
   pthread_mutex_lock(&library_lock);
   if (copy) {
      struct cached_library *slot = &libraries[cursor++ % ARRAY_SIZE(libraries)];
      drop_library(slot);
      *slot = (struct cached_library){dev, version, mode, functions, hash, copy, mtl_retain(lib)};
   }
   compile_ns += (end.tv_sec - begin.tv_sec) * 1000000000ll + end.tv_nsec - begin.tv_nsec;
   ++misses;
   if (misses == 1 || misses % 32 == 0)
      fprintf(stderr, "KK-MSL hits=%llu misses=%llu compile_ms=%.1f\n",
              (unsigned long long)hits, (unsigned long long)misses, compile_ns / 1e6);
   pthread_mutex_unlock(&library_lock);
   return lib;
}

