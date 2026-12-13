"""Build a diagnostic ICD from the existing x86_64 Mesa build, without modifying it."""
from pathlib import Path
import argparse
import os
import shlex
import shutil
import subprocess
import tempfile

# KK_MESA_BUILD: the Mesa build tree made by build/kosmickrisp.sh (.../externals/mesa/build-target).
# KK_BASE_ICD:   directory with the stock kosmickrisp_mesa_icd.json from that build.
# KK_OUT_ROOT:   where variant directories (e.g. flow/) are written. Defaults to this directory.
build = Path(os.environ["KK_MESA_BUILD"])
original = Path(os.environ["KK_BASE_ICD"])
parser = argparse.ArgumentParser(description=__doc__)
variant = parser.add_mutually_exclusive_group()
variant.add_argument("--control", action="store_true", help="keep push descriptors enabled")
variant.add_argument("--live", action="store_true", help="stock descriptor path with switchable queue and vertex diagnostics")
variant.add_argument("--safe-vs", action="store_true", help="precise Metal vertex arithmetic and aggregate draw counters")
variant.add_argument("--precise", action="store_true", help="safe-vs without queue or draw instrumentation")
variant.add_argument("--precise-oq", action="store_true", help="allocation experiment only, incorrect visibility above 32768")
variant.add_argument("--paged", action="store_true", help="precise plus separate visibility buffers for overflow pools")
variant.add_argument("--perf", action="store_true", help="paged plus MSL reuse, batched visibility writes and frame timing")
variant.add_argument("--steady", action="store_true", help="reuse depth settings with batched visibility writes")
variant.add_argument("--timings", action="store_true", help="steady plus aggregate Metal and host timings")
variant.add_argument("--flow", action="store_true", help="timings plus wait attribution and optional disk cache")
variant.add_argument("--flowpass", action="store_true", help="flow plus render/compute encoder and render pass split counters (KK-PASS)")
variant.add_argument("--fastinv", action="store_true", help="flow, but fast vertex math with an invariant position ([[position, invariant]] + preserveInvariance) instead of safe/precise")
variant.add_argument("--flowvi", action="store_true", help="separate flow build for testing reuse across vertex input layouts")
variant.add_argument("--flowstage", action="store_true", help="flow with per-stage times and optional concurrent Metal library creation")
args = parser.parse_args()
# fastinv = flow + a narrower precision fix: only the position output is computed conservatively.
fastinv = args.fastinv
flowpass = args.flowpass
if fastinv or flowpass or args.flowvi or args.flowstage:
    args.flow = True
if args.flow:
    import flow
timings = args.timings or args.flow
steady = args.steady or timings
timed = args.perf or steady
paged = args.paged or timed
here = Path(__file__).resolve().parent
out = Path(os.environ.get("KK_OUT_ROOT", here)) / next((key.replace("_", "-") for key, enabled in vars(args).items()
                   if enabled and key != "flow"), "flow" if args.flow else "out")
out.mkdir(parents=True, exist_ok=True)
vk = Path("src/kosmickrisp/vulkan")
lib = "libvulkan_kosmickrisp.dylib"
os.environ["SDKROOT"] = subprocess.check_output(["xcrun", "--show-sdk-path"], text=True).strip()

def command(target, compiler):
    lines = subprocess.check_output(["ninja", "-t", "commands", str(target)],
                                    cwd=build, text=True).splitlines()
    args = shlex.split(lines[-1])
    if args[0] != compiler or args[args.index("-o")+1] != str(target):
        raise RuntimeError(f"Unexpected build command for {target}")
    return args

def run(args):
    subprocess.run(args, cwd=build, check=True)

def with_timings(code, name):
    scopes = {
        "kk_shader.c": [("kk_compile_shaders", "COMPILE"), ("kk_deserialize_shader", "COMPILE")],
        "kk_sync.c": [("kk_timeline_wait", "SYNC_WAIT")],
        "kk_query_pool.c": [("kk_query_wait_for_available", "QUERY_WAIT")],
        "wsi_common_metal.c": [("wsi_metal_swapchain_acquire_next_image", "ACQUIRE")],
    }
    if name not in scopes and name != "kk_queue.c":
        return code
    code = '#include "timing-stats.h"\n' + code
    for func, kind in scopes.get(name, []):
        pos = code.index("\n{\n", code.index("\n" + func + "(")) + 3
        code = code[:pos] + f"   TIME_SCOPE({kind});\n" + code[pos:]
    if name == "kk_queue.c":
        pos = code.index("static void\ncheck_device_lost(")
        code = code[:pos] + (here / "timing-stats.inc").read_text() + code[pos:]
        pos = code.index("\n{\n", code.index("\ncheck_device_lost(")) + 3
        code = code[:pos] + "   record_feedback(data);\n" + code[pos:]
        pos = code.index("      owner = queue;")
        code = code[:pos] + "      sample_costs(0, 0, 0);\n" + code[pos:]
        pos = code.index("      if (sum >= 2000000000ull || n == 512)")
        code = code[:pos] + "      sample_costs(n, delta, sum >= 2000000000ull || n == 512);\n" + code[pos:]
        if flowpass:
            code = code[:pos] + "      if (sum >= 2000000000ull || n == 512)\n         stalzone_passes_report(n);\n" + code[pos:]
            pos = code.index("static void\ncheck_device_lost(")
            code = code[:pos] + (here / "passes.inc").read_text() + code[pos:]
    return code

def compile_object(work, name):
    obj = name + ".o"
    target = Path("src/vulkan/wsi/libvulkan_wsi.a.p") if name == "wsi_common_metal.c" else vk / "libkk.a.p"
    if args.flow and name in flow.runtime:
        target = Path("src/vulkan/runtime/libvulkan_lite_runtime.a.p")
    if args.flow and name == "disk_cache_os.c":
        target = Path("src/util/libmesa_util.a.p")
    if name == "msl_iomap.c":
        target = Path("src/kosmickrisp/compiler/libmsl_compiler.a.p")
    if name == "mtl_compiler.m":
        target = Path("src/kosmickrisp/bridge/libmtl_bridge.a.p")
    cc = command(target / obj, "clang")
    src = (build / cc[cc.index("-c")+1]).resolve()
    code = src.read_text()
    if paged and name in ("kk_query_pool.c", "kk_cmd_buffer.c"):
        code = (work / name).read_text()
        if timed and name == "kk_cmd_buffer.c":
            start = code.index("   util_dynarray_foreach(&cmd->post_render_writes,")
            end = code.index("   util_dynarray_clear(&cmd->post_render_writes);", start)
            code = code[:start] + (here / "batch-writes.inc").read_text() + code[end:]
            if steady:
                anchor = "   mtl_release(cmd->argument_table);"
                if code.count(anchor) != 1:
                    raise RuntimeError("Review command buffer lifetime")
                code = code.replace(anchor, """   for (unsigned i = 0; i < 16; ++i)
      if (paged_cmd(cmd)->depth_cache[i])
         mtl_release(paged_cmd(cmd)->depth_cache[i]);
""" + anchor)
    elif steady and name == "kk_cmd_draw.c":
        pos = code.index("static void\nkk_flush_pipeline(")
        code = code[:pos] + (here / "steady-draw.inc").read_text() + code[pos:]
        anchor = "kk_compile_depth_stencil_state(\n         device, &dyn->ds, has_depth, has_stencil)"
        if code.count(anchor) != 1:
            raise RuntimeError("Review dynamic depth state")
        code = code.replace(anchor, "steady_depth_state(cmd, &dyn->ds, has_depth, has_stencil)")
    elif timed and name == "kk_queue.c":
        pos = code.index("static VkResult kk_queue_submit_locked(")
        code = code[:pos] + (here / "present-stats.inc").read_text() + code[pos:]
        pos = code.index("         mtl_release(cmd_buffer->drawable);")
        code = code[:pos] + "         measure_present(queue);\n" + code[pos:]
    elif timed and name == "kk_wsi.c":
        anchor = "   VK_FROM_HANDLE(kk_image, image, vk_image);"
        pos = code.index(anchor, code.index("kk_bind_drawable_to_vkimage(")) + len(anchor)
        code = "#include <stdio.h>\n" + code[:pos] + """
   static uint64_t previous_size;
   uint32_t width = image->vk.extent.width, height = image->vk.extent.height;
   uint64_t size = ((uint64_t)width << 32) | height;
   if (__atomic_load_n(&previous_size, __ATOMIC_RELAXED) != size &&
       __atomic_exchange_n(&previous_size, size, __ATOMIC_RELAXED) != size)
      fprintf(stderr, "KK-PERF drawable=%ux%u\\n", width, height);
""" + code[pos:]
    elif args.perf and name == "kk_device.c":
        anchor = "kk_release_compiler(struct kk_device *dev)\n{"
        if code.count(anchor) != 1:
            raise RuntimeError("Review Metal compiler lifetime")
        code = code.replace(anchor, anchor + """
   extern void kk_clear_library_cache(struct kk_device *dev);
   kk_clear_library_cache(dev);""")
    elif args.precise_oq and name == "kk_device.c":
        anchor = "KK_MAX_OCCLUSION_QUERIES);"
        if code.count(anchor) != 1 or "kk_query_table_init(dev, &dev->occlusion_queries," not in code:
            raise RuntimeError("Review occlusion query allocation")
        # Both the Metal remapping kernel and the command state use unsigned 16-bit indices.
        code = code.replace(anchor, "65536u);")
    elif args.precise_oq and name == "kk_query_table.c":
        anchor = "         index = table->next_query++;"
        if code.count(anchor) != 1:
            raise RuntimeError("Review query table high water mark")
        code = "#include <stdio.h>\n" + code.replace(anchor, anchor + """
         if (table == &dev->occlusion_queries &&
             (index == 0 || index == 32768 || !(table->next_query % 4096)))
            fprintf(stderr, "KK-OQ high=%u capacity=%u\\n",
                    table->next_query, table->max_alloc);""")
    elif (args.safe_vs or args.precise or args.precise_oq or paged) and name == "kk_shader.c":
        anchor = "mtl_library *vertex_library = mtl_new_library("
        fast = "MTL_MATH_MODE_FAST, MTL_MATH_FLOATING_POINT_FUNCTIONS_FAST"
        start = code.index(anchor)
        end = code.index("if (vertex_library == NULL)", start)
        if code[start:end].count(fast) != 1:
            raise RuntimeError("Review vertex library flags")
        mode = "fast-invariant" if fastinv else "safe-precise"
        body = code[start:end] if fastinv else code[start:end].replace(fast, "MTL_MATH_MODE_SAFE, MTL_MATH_FLOATING_POINT_FUNCTIONS_PRECISE")
        code = "#include <stdio.h>\n" + code[:start] + """static int reported;
   if (!__atomic_exchange_n(&reported, 1, __ATOMIC_RELAXED))
      fprintf(stderr, "KK-STATS vertex=%s\\n");
   """ % mode + body + code[end:]
        if args.perf:
            pos = code.index("static mtl_render_pipeline_state *\nkk_new_render_pipeline(")
            end = code.index("   return render;", pos)
            anchor = "mtl_new_library(\n      device->mtl_compiler_handle,"
            if code[pos:end].count(anchor) != 2:
                raise RuntimeError("Review Metal library creation")
            code = (code[:pos] + (here / "library-cache.inc").read_text() +
                    code[pos:end].replace(anchor, "cached_library(\n      device,") + code[end:])
    elif args.safe_vs and name == "kk_queue.c":
        anchor = "         mtl_command_queue_signal_drawable("
        if code.count(anchor) != 1:
            raise RuntimeError("Review drawable signal")
        code = code.replace(anchor, """         extern void stalzone_probe_window(void);
         stalzone_probe_window();
""" + anchor)
    elif args.safe_vs and name == "kk_cmd_draw.c":
        anchor = "static void\nkk_draw_flushed("
        count = "   bool draw_requires_unroll = requires_unroll(cmd, data);"
        if code.count(anchor) != 1 or code.count(count) != 1:
            raise RuntimeError("Review draw counters")
        code = code.replace(anchor, (here / "draw-stats.inc").read_text() + "\n" + anchor)
        code = code.replace(count, count + "\n   probe_count(cmd, data, draw_was_predicated, draw_requires_unroll);")
    elif name == "kk_queue.c":
        anchor = "struct kk_commit_data {"
        submit = "   VkResult result = kk_queue_submit_locked(queue, submit);"
        unlock = "   simple_mtx_unlock(&dev->atomic64.lock);\n   return result;"
        if any(code.count(s) != 1 for s in (anchor, submit, unlock)):
            raise RuntimeError("Review queue submission hooks for this revision")
        code = code.replace(anchor, (here / "live-queue.inc").read_text() + "\n" + anchor)
        code = code.replace(submit, "   stalzone_poll_mode();\n" + submit)
        code = code.replace(unlock, """   simple_mtx_unlock(&dev->atomic64.lock);
   if (result == VK_SUCCESS && submit->command_buffer_count)
      stalzone_drain(queue);
   return result;""")
    elif name == "kk_cmd_draw.c":
        code = "#include <stdio.h>\n" + code
        pos = code.index("\n{\n", code.index("\nkk_flush_gfx_state(")) + 3
        code = code[:pos] + (here / "live-draw.inc").read_text() + code[pos:]
    elif name == "kk_physical_device.c" and not args.flow:
        for field in ("KHR_push_descriptor", "pushDescriptor"):
            line = f".{field} = true,"
            if code.count(line) != 1:
                raise RuntimeError(f"Check {field} in this Mesa revision")
            code = code.replace(line, f".{field} = false,")
    elif name == "kk_cmd_buffer.c":
        # Report each path once, with no addresses, payloads or game data.
        code = "#include <stdio.h>\n" + code
        for func, arg, path in (("kk_bind_descriptor_sets", "info->firstSet", "bind"),
                                ("kk_CmdPushDescriptorSetWithTemplate2KHR",
                                 "pPushDescriptorSetWithTemplateInfo->set", "push-template")):
            pos = code.index("\n{\n", code.index("\n" + func + "(")) + 3
            code = code[:pos] + f"""   static int reported;
   if ({arg} == 0 && !__atomic_load_n(&reported, __ATOMIC_RELAXED) &&
       !__atomic_exchange_n(&reported, 1, __ATOMIC_RELAXED))
      fprintf(stderr, "KK-PROBE set0={path}\\n");
""" + code[pos:]
    if name == "msl_iomap.c":
        # Vertex output struct only (first use): mark the clip-space position invariant.
        old = """         varying_slot_semantic(ctx, location, c);
         P(ctx, ";\\n");"""
        start = code.index("\nvs_output_block(")
        pos = code.index(old, start)
        code = code[:pos] + """         if (location == VARYING_SLOT_POS) {
            P(ctx, "[[position, invariant]]");
         } else {
            varying_slot_semantic(ctx, location, c);
         }
         P(ctx, ";\\n");""" + code[pos + len(old):]
    if name == "mtl_compiler.m":
        old = "      opts.mathFloatingPointFunctions = (MTLMathFloatingPointFunctions)math_fp_fns;"
        if code.count(old) != 1:
            raise RuntimeError("Review Metal compile options")
        code = code.replace(old, old + "\n      opts.preserveInvariance = YES; /* [[position, invariant]] */")
    if flowpass and name == "kk_cmd_buffer.c":
        code = '#include "passes.h"\n' + code
        for old, new in (
            ("   /* Ensure no other active encoder, aka compute */\n   cs_end(cmd);\n",
             "   /* Ensure no other active encoder, aka compute */\n   cs_end(cmd);\n   PASS_HIT(PASS_RENDER);\n"),
            ("   /* If we are inside render, we need to force a restart later */\n   if (cmd->metal.render) {\n",
             "   /* If we are inside render, we need to force a restart later */\n   if (cmd->metal.render) {\n      PASS_HIT(PASS_SPLIT_COMPUTE);\n"),
            ("      cmd->metal.compute = mtl_new_compute_command_encoder(cmd->metal.cmd_buf);\n",
             "      cmd->metal.compute = mtl_new_compute_command_encoder(cmd->metal.cmd_buf);\n      PASS_HIT(PASS_COMPUTE);\n"),
            ("          kk_barrier_requires_encoder_split(cmd, pDependencyInfo)) {\n",
             "          kk_barrier_requires_encoder_split(cmd, pDependencyInfo)) {\n         PASS_INC(PASS_SPLIT_BARRIER);\n"),
            ("             * render passes. So we can just use the intra-encoder barrier here.\n             */\n",
             "             * render passes. So we can just use the intra-encoder barrier here.\n             */\n            PASS_INC(PASS_BARRIER_INTRA);\n")):
            if code.count(old) != 1:
                raise RuntimeError("Review pass counter anchor: " + old)
            code = code.replace(old, new)
    if args.flow and name == "kk_cmd_draw.c":   # flow, flowpass, fastinv
        # Opt-in KK_FLAT_FIRST=1: treat flat varyings as first-vertex provoking instead of unrolling every
        # such draw through a compute pass (which splits the render pass). Same result whenever the flat
        # values are equal on all vertices of a primitive (material/layer ids), which is the common case.
        old = "   struct kk_shader *fs = cmd->state.shaders[MESA_SHADER_FRAGMENT];\n\n   /* If the last vertex is provoking"
        if code.count(old) != 1:
            raise RuntimeError("Review flatshade unroll")
        code = "#include <stdio.h>\n#include <stdlib.h>\n" + code.replace(old, """   static int flat_first = -1;
   if (flat_first < 0) {
      const char *e = getenv("KK_FLAT_FIRST");
      flat_first = e && e[0] == '1';
      if (flat_first)
         fprintf(stderr, "KK-STATS flat=first\\n");
   }
   if (flat_first)
      return false;
""" + old)
    if flowpass and name == "kk_cmd_draw.c":
        old = "   bool draw_requires_unroll = requires_unroll(cmd, data);"
        if code.count(old) != 1:
            raise RuntimeError("Review draw counter anchor")
        code = '#include "passes.h"\n' + code.replace(old, old + """
   PASS_INC(PASS_DRAW);
   if (draw_requires_unroll) {
      PASS_INC(PASS_UNROLL);
      if (data->prim == MESA_PRIM_TRIANGLE_FAN)
         PASS_INC(PASS_U_FAN);
      else if (data->indexed && data->index_buffer_el_size_B == 1)
         PASS_INC(PASS_U_INDEX8);
      else if (requires_unroll_index_promotion(data))
         PASS_INC(PASS_U_INDEX_PROMOTE);
      else if (requires_unroll_robustness(cmd, data))
         PASS_INC(PASS_U_ROBUST);
      else if (requires_unroll_restart(cmd, data))
         PASS_INC(PASS_U_RESTART);
      else if (requires_unroll_flatshade(cmd, data))
         PASS_INC(PASS_U_FLAT);
      PASS_INC(data->prim == MESA_PRIM_TRIANGLES ? PASS_U_TRIS :
               data->prim == MESA_PRIM_TRIANGLE_STRIP ? PASS_U_STRIP : PASS_U_OTHER_PRIM);
      PASS_INC(!data->indexed ? PASS_U_NONINDEXED :
               data->index_buffer_el_size_B == 2 ? PASS_U_IDX16 : PASS_U_IDX32);
   }""")
    if timings:
        code = with_timings(code, name)
    if args.flow:
        code = flow.instrument(code, name)
        if args.flowvi and name == "kk_shader.c":
            code = flow.vertex_input_experiment(code)
        if args.flowstage and name == "kk_shader.c":
            code = flow.stage_experiment(code)
    (work / src.name).write_text(code)
    for flag, name in (("-c", src.name), ("-o", obj), ("-MF", obj+".d"), ("-MQ", obj)):
        cc[cc.index(flag)+1] = str(work / name)
    run(cc)
    return str(work / obj)

with tempfile.TemporaryDirectory(dir=out) as tmp:
    work = Path(tmp)
    if timings:
        shutil.copyfile(here / "timing-stats.h", work / "timing-stats.h")
    if flowpass:
        shutil.copyfile(here / "passes.h", work / "passes.h")
    if paged:
        for name in ("kk_query_pool.c", "kk_cmd_buffer.c"):
            cc = command(vk / "libkk.a.p" / (name + ".o"), "clang")
            shutil.copyfile(build / cc[cc.index("-c")+1], work / name)
        header = (here / "query-pages.h").read_text()
        if steady:
            slot = "   struct kk_bo *bound_oq;"
            if header.count(slot) != 1:
                raise RuntimeError("Review command buffer extension")
            header = header.replace(slot, slot + "\n   mtl_depth_stencil_state *depth_cache[16];")
        (work / "query-pages.h").write_text(header)
        subprocess.run(["patch", "-F", "0", "-p0", "-i", str(here / "query-pages.patch")],
                       cwd=work, check=True)
        if args.flow:
            flow.prepare(work, (build / cc[cc.index("-c")+1]).resolve().parent)
        objects = [compile_object(work, name) for name in ("kk_shader.c", "kk_query_pool.c", "kk_cmd_buffer.c")]
        if args.flow:
            objects.extend(compile_object(work, name) for name in ("kk_device.c", "kk_physical_device.c", "disk_cache_os.c", *flow.runtime))
        if timings:
            objects.extend(compile_object(work, name) for name in ("kk_sync.c", "wsi_common_metal.c"))
        if timed:
            objects.append(compile_object(work, "kk_queue.c"))
            objects.append(compile_object(work, "kk_wsi.c"))
        if steady:
            objects.append(compile_object(work, "kk_cmd_draw.c"))
        if args.perf:
            objects.append(compile_object(work, "kk_device.c"))
    elif args.precise_oq:
        objects = [compile_object(work, name) for name in ("kk_shader.c", "kk_device.c", "kk_query_table.c")]
    elif args.precise:
        objects = [compile_object(work, "kk_shader.c")]
    elif args.safe_vs:
        objects = [compile_object(work, name) for name in ("kk_queue.c", "kk_cmd_draw.c", "kk_shader.c")]
    elif args.live:
        objects = [compile_object(work, name) for name in ("kk_queue.c", "kk_cmd_draw.c")]
    else:
        objects = [compile_object(work, "kk_cmd_buffer.c")]
        if not args.control:
            objects.append(compile_object(work, "kk_physical_device.c"))
    extra = {}
    if fastinv:
        for name, lib_a in (("msl_iomap.c", "src/kosmickrisp/compiler/libmsl_compiler.a"),
                            ("mtl_compiler.m", "src/kosmickrisp/bridge/libmtl_bridge.a")):
            obj = compile_object(work, name)
            copy = work / Path(lib_a).name
            shutil.copyfile(build / lib_a, copy)
            run(["/usr/bin/ar", "rs", str(copy), obj])
            extra[lib_a] = str(copy)
    archive = work / "libkk.a"
    shutil.copyfile(build / vk / "libkk.a", archive)
    run(["/usr/bin/ar", "rs", str(archive), *objects])
    ld = command(vk / lib, "clang++")
    ld[ld.index(str(vk / "libkk.a"))] = str(archive)
    for lib_a, copy in extra.items():
        ld[ld.index(lib_a)] = copy
    ld[ld.index("-o")+1] = str(work / lib)
    run(ld)
    run(["codesign", "-f", "-s", "-", str(work / lib)])
    run(["codesign", "--verify", str(work / lib)])
    (work / lib).replace(out / lib)
    manifest = "kosmickrisp_mesa_icd.json"
    shutil.copyfile(original / manifest, out / manifest)
    print(out / manifest)
