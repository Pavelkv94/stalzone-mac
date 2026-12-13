   /* A poll never authorizes early success. Only the Metal event itself
    * decides whether the requested value has actually been reached. */
   unsigned kind = timeout_ms == 0 ? 0 : abs_timeout_ns == OS_TIMEOUT_INFINITE ? 2 : 1;
   unsigned outstanding = __atomic_load_n(&flow_pending, __ATOMIC_RELAXED);
   int latest = wait_value && wait_value == __atomic_load_n(&timeline->last_queued, __ATOMIC_RELAXED);
   int completed;
   if (!kind && timeline->direct_poll) {
      completed = mtl_shared_event_get_signaled_value(timeline->mtl_handle) >= wait_value;
   } else {
      completed = mtl_shared_event_wait_until_signaled_value(
         timeline->mtl_handle, wait_value, timeout_ms);
   }
   flow_wait(kind, completed, outstanding, latest, timing_now() - timer.start);
