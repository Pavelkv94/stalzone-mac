/* Count recorded draws between drawable submissions. The recording thread
 * can lead submission, so these windows are not exact frame boundaries.
 * No addresses, buffer contents or individual draw commands are logged. */
#include <pthread.h>
#include <stdio.h>
static pthread_mutex_t probe_lock = PTHREAD_MUTEX_INITIALIZER;
struct probe_counts {
   unsigned total, packed, indexed, indirect, predicated, unroll, empty_vb;
   uint64_t elements;
};
static struct probe_counts stats;
static unsigned windows;

static void
probe_count(struct kk_cmd_buffer *cmd, const struct kk_draw_command *data,
            bool predicated, bool unroll)
{
   const struct vk_dynamic_graphics_state *dyn = &cmd->vk.dynamic_graphics_state;
   const struct kk_shader *vs = cmd->state.shaders[MESA_SHADER_VERTEX];
   bool packed = false, missing = false;
   if (vs && dyn->vi) {
      unsigned slot = 0;
      u_foreach_bit(i, vs->info.vs.attribs_read) {
         if (dyn->vi->attributes_valid & BITFIELD_BIT(i)) {
            if (dyn->vi->attributes[i].format == VK_FORMAT_R16G16B16A16_SNORM)
               packed = true;
            if (!cmd->state.gfx.descriptors.root.draw.attrib_base[slot])
               missing = true;
         }
         slot++;
      }
   }
   uint64_t elements = 0;
   if (packed && !data->indirect) {
      for (uint32_t j = 0; j < data->draw_count; j++)
         elements += data->indexed ? data->indexed_draws[j].indexCount :
                                     data->draws[j].vertexCount;
   }
   pthread_mutex_lock(&probe_lock);
   stats.total++;
   if (packed) {
      stats.packed++;
      stats.indexed += data->indexed;
      stats.indirect += data->indirect;
      stats.predicated += predicated;
      stats.unroll += unroll;
      stats.empty_vb += missing;
      stats.elements += elements;
   }
   pthread_mutex_unlock(&probe_lock);
}

void stalzone_probe_window(void);
void
stalzone_probe_window(void)
{
   pthread_mutex_lock(&probe_lock);
   struct probe_counts c = stats;
   stats = (struct probe_counts){0};
   unsigned n = ++windows;
   pthread_mutex_unlock(&probe_lock);
   /* Bounded groups of consecutive samples, even in a long session. */
   if (n <= 8 || n % 300 < 20)
      fprintf(stderr, "KK-STATS window=%u all=%u snorm=%u indexed=%u indirect=%u predicated=%u unroll=%u empty_vb=%u elements=%llu\n",
         n, c.total, c.packed, c.indexed, c.indirect, c.predicated,
         c.unroll, c.empty_vb, (unsigned long long)c.elements);
}
