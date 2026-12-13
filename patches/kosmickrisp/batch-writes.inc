   /* Adjacent query availability words have distinct targets. Keep the
    * barrier between runs if the address order changes or repeats. */
   const struct libkk_imm_write *writes = cmd->post_render_writes.data;
   const unsigned write_count = util_dynarray_num_elements(
      &cmd->post_render_writes, struct libkk_imm_write);
   for (unsigned first = 0, end; first < write_count; first = end) {
      end = first + 1;
      while (end < write_count && end - first < 1024 &&
             writes[end].address > writes[end - 1].address)
         ++end;
      const unsigned n = end - first;
      if (n >= 4) {
         struct kk_ptr batch = kk_pool_upload(cmd, &writes[first], n * sizeof(*writes), 8);
         if (likely(batch.cpu)) {
            libkk_write_u32_array(cmd, kk_grid_1d(n), true, batch.gpu);
            continue;
         }
      }
      for (unsigned j = first; j < end; j++)
         libkk_write_u32(cmd, kk_grid_1d(1), true, writes[j].address, writes[j].value);
   }
