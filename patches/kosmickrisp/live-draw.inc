   extern unsigned stalzone_kk_mode;
   if (__atomic_load_n(&stalzone_kk_mode, __ATOMIC_RELAXED) & 2u) {
      static int reported;
      if (!__atomic_load_n(&reported, __ATOMIC_RELAXED) &&
          !__atomic_exchange_n(&reported, 1, __ATOMIC_RELAXED))
         fprintf(stderr, "KK-LIVE refresh vertex bindings active\n");
      cmd->state.gfx.dirty |= KK_DIRTY_VB;
      cmd->state.gfx.descriptors.root_dirty = true;
   }
