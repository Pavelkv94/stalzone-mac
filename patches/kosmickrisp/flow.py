"""Opt-in driver instrumentation and isolated Mesa cache, for --flow only."""
from pathlib import Path
import shutil

here = Path(__file__).resolve().parent
runtime = {
    "vk_fence.c": {"WaitForFences": "FENCE", "GetFenceStatus": "FENCE"},
    "vk_queue.c": {"QueueWaitIdle": "IDLE"},
    "vk_semaphore.c": {"WaitSemaphores": "SEM"},
}

def once(code, old, new):
    if code.count(old) != 1:
        raise RuntimeError(f"Review Mesa source around {old!r}")
    return code.replace(old, new)

def prepare(work, source):
    shutil.copyfile(here / "flow.h", work / "flow.h")
    header = (source / "kk_sync.h").read_text()
    slot = "   mtl_shared_event *mtl_handle;"
    (work / "kk_sync.h").write_text(once(header, slot, slot + """
   uint64_t last_queued;
   int direct_poll;"""))
    stats = (work / "timing-stats.h").read_text()
    (work / "timing-stats.h").write_text(once(stats, "ACQUIRE, KIND_COUNT", "ACQUIRE, RESTORE, KIND_COUNT"))

def stage_experiment(code):
    """Split library work from final Metal pipeline creation in the test ICD."""
    header = "static mtl_render_pipeline_state *\nkk_new_render_pipeline("
    code = once(code, header, (here / "stage.inc").read_text() + "\n" + header)
    for kind, fresh in (("COMPILE", "true"), ("RESTORE", "false")):
        key = f"   TIME_SCOPE({kind});"
        code = once(code, key, key + f"\n   STAGE_SCOPE({fresh});")
    key = "   mtl_library *vertex_library = mtl_new_library("
    i = code.index(key)
    j = code.index("   mtl_function_descriptor *fragment_function =", i)
    original = code[i:j]
    if (original.count("mtl_new_library(") != 2 or
        "MTL_MATH_MODE_SAFE, MTL_MATH_FLOATING_POINT_FUNCTIONS_PRECISE" not in original or
        "MTL_MATH_MODE_FAST, MTL_MATH_FLOATING_POINT_FUNCTIONS_FAST" not in original):
        raise RuntimeError("Review Metal library flags and creation sequence")
    code = once(code, original, """   struct stage_request pair[2] = {
      {.compiler = device->mtl_compiler_handle, .code = vs_data->code,
       .version = pdev->info.msl_version},
      {.compiler = device->mtl_compiler_handle, .code = fs_data->code,
       .version = pdev->info.msl_version},
   };
   struct stage_scope *current = stage_current;
   uint64_t begin = timing_now();
   if (current && current->compile && stage_parallel) {
      /* Synchronous join, both source buffers remain valid until return. */
      dispatch_apply_f(2, DISPATCH_APPLY_AUTO, pair, stage_create);
   } else {
      stage_create(pair, 0);
      if (pair[0].result)
         stage_create(pair, 1);
   }
   if (current) {
      current->libs_ns += timing_now() - begin;
      current->vs_ns += pair[0].elapsed;
      current->fs_ns += pair[1].elapsed;
   }
   mtl_library *vertex_library = pair[0].result;
   mtl_library *fragment_library = pair[1].result;
   if (!vertex_library || !fragment_library) {
      if (vertex_library) mtl_release(vertex_library);
      if (fragment_library) mtl_release(fragment_library);
      return NULL;
   }
   mtl_function_descriptor *vertex_function =
      mtl_new_library_function_descriptor(vertex_library, vs_data->entrypoint_name);
""")
    code = once(code, "destroy_vertex:\n   mtl_release(vertex_function);",
                "   mtl_release(vertex_function);")
    key = "   render =\n      mtl_new_render_pipeline(device->mtl_compiler_handle, pipeline_descriptor);"
    return once(code, key, "   begin = timing_now();\n" + key +
                "\n   if (current) current->pso_ns += timing_now() - begin;")


def vertex_input_experiment(code):
    """Optional flowvi build. Keep the actual draw state and formats intact."""
    code = once(code, "struct kk_vs_key {", (here / "vi-reuse.inc").read_text() + "\nstruct kk_vs_key {")
    key = "   key->vi = *state->vi;"
    code = once(code, key, key + """
   pthread_once(&vi_once, vi_config);
   if (vi_audit) {
      unsigned offsets = 0, strides = 0;
      u_foreach_bit(i, key->vi.bindings_valid)
         strides += key->vi.bindings[i].stride != 0;
      u_foreach_bit(i, key->vi.attributes_valid)
         offsets += key->vi.attributes[i].offset != 0;
      fprintf(stderr, "KK-VI key offsets=%u strides=%u\\n", offsets, strides);
   }
   if (vi_reuse) {
      u_foreach_bit(i, key->vi.bindings_valid)
         key->vi.bindings[i].stride = 0;
      u_foreach_bit(i, key->vi.attributes_valid)
         key->vi.attributes[i].offset = 0;
   }""")
    anchor = "      kk_populate_vs_key(&key, state);"
    code = once(code, anchor, anchor + """
      if (vi_reuse) {
         static const char tag[] = "kk-flowvi-v1";
         _mesa_blake3_update(&blake3_ctx, tag, sizeof(tag));
      }""")
    for kind in ("COMPILE", "RESTORE"):
        key = f"   TIME_SCOPE({kind});"
        code = once(code, key, key + f'\n   VI_TIMING("{kind}");')
    return code


def instrument(code, name):
    if name == "disk_cache_os.c":
        # Mesa's multi-file writer skips existing entries. Report checksum
        # failure separately from I/O or allocation errors, then let Mesa
        # evict only that entry so recompilation can replace it.
        key = "parse_and_validate_cache_item(struct disk_cache *cache, void *cache_item,"
        code = once(code, key, key + " bool *bad_crc,")
        key = "parse_and_validate_cache_item(cache, cache_item, cache_tem_size, size);"
        if code.count(key) != 2:
            raise RuntimeError("Review Mesa cache backends")
        code = code.replace(key, key.replace("cache_tem_size", "NULL, cache_tem_size"))
        key = "if (cf_data->crc32 != util_hash_crc32(data, cache_data_size))"
        code = once(code, key + "\n      goto fail;", key + """ {
      if (bad_crc) *bad_crc = true;
      goto fail;
   }""")
        key = "    uint8_t *uncompressed_data =\n       parse_and_validate_cache_item(cache, data, sb.st_size, size);"
        return once(code, key, """   bool bad_crc = false;
   uint8_t *uncompressed_data =
      parse_and_validate_cache_item(cache, data, &bad_crc, sb.st_size, size);
   if (bad_crc) {
      struct stat current;
      if (lstat(filename, &current) == 0 && S_ISREG(current.st_mode) &&
          current.st_dev == sb.st_dev && current.st_ino == sb.st_ino) {
         disk_cache_evict_item(cache, filename);
         filename = NULL;
      }
   }""")
    if name in runtime:
        for op, source in runtime[name].items():
            pos = code.index("\n{\n", code.index("\nvk_common_" + op + "(")) + 3
            code = code[:pos] + f"   FLOW_SOURCE(FLOW_{source});\n" + code[pos:]
    elif name == "kk_queue.c":
        code = once(code, '"compile", "acquire"', '"compile", "acquire", "restore"')
        code = once(code, "   if (!n || report) {\n      unsigned bad", """   if (!n || report) {
      flow_report(report);
      unsigned bad""")
        code = once(code, "   record_feedback(data);", "   flow_done();\n   record_feedback(data);")
        key = "   mtl_command_queue_commit(queue->mtl_handle,"
        code = once(code, key, "   flow_start();\n" + key)
        key = "   simple_mtx_lock(&dev->atomic64.lock);"
        code = once(code, key, "   flow_submitter = 1;\n" + key)
        key = "                       signal->signal_value);"
        code = once(code, key, key + """
      __atomic_store_n(&sync->last_queued, signal->signal_value, __ATOMIC_RELAXED);""")
        code += "\n" + (here / "flow.inc").read_text()
    elif name == "kk_sync.c":
        key = "   timeline->mtl_handle = mtl_new_shared_event(dev->mtl_handle);"
        code = once(code, key, key + """
   timeline->last_queued = 0;
   const char *opt = getenv("KK_DIRECT_POLL");
   timeline->direct_poll = opt && !strcmp(opt, "1");""")
        start = code.index("   int completed = mtl_shared_event_wait_until_signaled_value(")
        end = code.index("   return completed", start)
        code = code[:start] + (here / "flow-wait.inc").read_text() + code[end:]
    elif name == "kk_physical_device.c":
        key = "   memcpy(pdev->vk.properties.shaderBinaryUUID, blake3, VK_UUID_SIZE);"
        code = once(code, key, key + """
#ifdef ENABLE_SHADER_CACHE
   const char *dir = getenv("MESA_SHADER_CACHE_DIR");
   const char *opt = getenv("KK_LOCAL_CACHE");
   if (dir && dir[0] == '/' && opt && !strcmp(opt, "1")) {
      char version[BLAKE3_HEX_LEN];
      _mesa_blake3_format(version, blake3);
      pdev->vk.disk_cache = disk_cache_create(pdev->vk.properties.deviceName, version, 0);
   }
#endif""")
        code = once(code, "fail_disk_cache:\n", "fail_disk_cache:\n   kk_physical_device_free_disk_cache(pdev);\n")
    elif name == "kk_device.c":
        key = "   result = kk_device_init_meta(dev);"
        code = once(code, key, r"""   if (pdev->vk.disk_cache && !dev->vk.disable_internal_cache) {
      struct vk_pipeline_cache_create_info cache_info = { .weak_ref = true };
      dev->vk.mem_cache = vk_pipeline_cache_create(&dev->vk, &cache_info, NULL);
   }
   const char *poll = getenv("KK_DIRECT_POLL");
   fprintf(stderr, "KK-MODE cache=%d direct_poll=%d\n",
           dev->vk.mem_cache != NULL, poll && !strcmp(poll, "1"));
""" + key)
        for key in ("fail_mem_cache:", "   kk_device_finish_lib(dev);"):
            code = once(code, key, key + """
   if (dev->vk.mem_cache) {
      vk_pipeline_cache_destroy(dev->vk.mem_cache, NULL);
      dev->vk.mem_cache = NULL;
   }""")
    elif name == "kk_shader.c":
        for op, kind in (("kk_compile_shaders", "compile"), ("kk_deserialize_shader", "restore")):
            pos = code.index("   TIME_SCOPE(COMPILE);", code.index("\n"+op+"("))
            code = code[:pos] + f"""   static unsigned seen;
   unsigned calls = __atomic_add_fetch(&seen, 1, __ATOMIC_RELAXED);
   if (!(calls & (calls-1)))
      fprintf(stderr, "KK-SHADER {kind}=%u\\n", calls);
   TIME_SCOPE({kind.upper()});""" + code[pos+len("   TIME_SCOPE(COMPILE);"):]
        key = "   const uint32_t code_length = blob_read_uint32(blob);"
        code = once(code, key, key + """
   if (blob->overrun || !entrypoint_length || !code_length ||
       (uint64_t)entrypoint_length + code_length > (uint64_t)(blob->end - blob->current) ||
       blob->current[entrypoint_length - 1] ||
       blob->current[(uint64_t)entrypoint_length + code_length - 1])
      return VK_ERROR_INCOMPATIBLE_SHADER_BINARY_EXT;""")
        key = "   blob_copy_bytes(blob, &info, sizeof(info));"
        code = once(code, key, key + """
   if (blob->overrun || (unsigned)info.stage >= MESA_SHADER_STAGES ||
       (info.stage == MESA_SHADER_VERTEX &&
        ((info.vs.additional_stages_bits >> MESA_SHADER_STAGES) ||
         (info.vs.additional_stages_bits & BITFIELD_BIT(MESA_SHADER_VERTEX)))))
      return VK_ERROR_INCOMPATIBLE_SHADER_BINARY_EXT;""")
    return '#include "flow.h"\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n' + code
