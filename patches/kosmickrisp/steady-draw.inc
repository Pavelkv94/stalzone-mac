#include "query-pages.h"

/* kk_gather_ds_info uses exactly compare_op and write_enable for depth.
 * Keep the full path for every stencil state. Each cache slot owns a retain
 * until its command buffer is destroyed, independent of the caller's retain. */
static mtl_depth_stencil_state *
steady_depth_state(struct kk_cmd_buffer *cmd, const struct vk_depth_stencil_state *ds,
                   bool has_depth, bool has_stencil)
{
   struct kk_device *device = kk_cmd_buffer_device(cmd);
   if (has_stencil && ds->stencil.test_enable)
      return kk_compile_depth_stencil_state(device, ds, has_depth, has_stencil);
   unsigned key = VK_COMPARE_OP_ALWAYS;
   if (has_depth && ds->depth.test_enable) {
      if ((unsigned)ds->depth.compare_op > VK_COMPARE_OP_ALWAYS)
         return kk_compile_depth_stencil_state(device, ds, has_depth, has_stencil);
      key = ds->depth.compare_op + (ds->depth.write_enable ? 8u : 0u);
   }
   mtl_depth_stencil_state **slot = &paged_cmd(cmd)->depth_cache[key];
   if (!*slot)
      *slot = kk_compile_depth_stencil_state(device, ds, has_depth, has_stencil);
   return *slot ? mtl_retain(*slot) : NULL;
}

