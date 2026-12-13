"""Restrict a Wine diagnostic stream to graphics metadata and crash signatures."""
import re
import sys
import time

patterns = [
    rb"^STZ-PTR pid=[0-9]+ ms=[0-9]+ calls=[0-9]+ us=[0-9]+\r?$",
    rb"^msync: up and running\.",
    rb"^KK-MODE cache=[01] direct_poll=[01]",
    rb"^KK-STAGE parallel=[01] trace=[01]",
    rb"^KK-STAGE path=(?:compile|restore) total_us=\d+ vs_us=\d+ fs_us=\d+ libs_us=\d+ pso_us=\d+",
    rb"^KK-SHADER (?:compile|restore)=\d+",
    rb"^KK-PIPE commits=\d+ prior_pending=\d+",
    rb"^KK-FLOW (?:poll|finite|infinite) calls=\d+ timeout=\d+ sum_ms=[\d.]+ peak_ms=[\d.]+ long5=\d+ sem=\d+ fence=\d+ idle=\d+ latest=\d+ submitter=\d+ pending=\d+",
    rb"^KK-TIMING n=\d+ over16=\d+ over50=\d+ over100=\d+ invalid_gpu=\d+",
    rb"^KK-COST (?:gpu|sync|query|compile|acquire|restore) calls=\d+ sum_ms=[\d.]+ peak_ms=[\d.]+ slow10=\d+",
    rb"^KK-PERF drawable=\d+x\d+",
    rb"^KK-PERF (?:sampling=drawable|n=\d+ fps=[\d.]+ p50_ms=[\d.]+ p95_ms=[\d.]+ max_ms=[\d.]+ over33=\d+)",
    rb"^KK-MSL hits=\d+ misses=\d+ compile_ms=[\d.]+",
    rb"^KK-(?:STATS flat=first|STATS vertex=(?:safe-precise|fast-invariant)|OQ extra_pools_total=\d+ slots=\d+)",
    rb"^KK-PASS frames=\d+ render=\d+ compute=\d+ split_compute=\d+ split_barrier=\d+ barrier_intra=\d+ draw=\d+ unroll=\d+",
    rb"^KK-PASS-CALLER [a-z_]+ \+0x[0-9a-f]+ count=\d+",
    rb"MESA-STAT trace_(?:open|write)_failed",
    rb"MESA-STAT frames=\d+ frame_ms=[\d.]+ swap_ms=[\d.]+ swap_wait_ms=[\d.]+ sync_ms=[\d.]+ syncs=[\d.]+ (?:trace=[01]|top\(count/wait\+exec ms per frame\):(?: [a-z_0-9]+=[\d.]+/[\d.]+\+[\d.]+)*(?: trace=[01])?)",
    rb"^KK-PASS-UNROLL fan=\d+ index8=\d+ index_promote=\d+ robust=\d+ restart=\d+ flat=\d+ tris=\d+ strip=\d+ other_prim=\d+ nonindexed=\d+ idx16=\d+ idx32=\d+",
    rb"^wine: Unhandled page fault on (?:read|write|execute) access to [0-9a-f]+ at address [0-9a-f]+",
    rb"Client of stalcraft has exited with exit code -?\d+",
    rb"Mesa: error: GL_[A-Z_]+(?: in [a-z0-9_]+)?",
    rb"ZINK: (?:vkCreateQueryPool|vkGetQueryPoolResults) failed(?: \(VK_[A-Z_]+\))?",
    rb"ZINK: failed to allocate vkq|Query table not large enough|VK_ERROR_(?:DEVICE_LOST|OUT_OF_[A-Z_]+)",
    rb"(?:libgallium_wgl|winevulkan|opengl32)\.dll\" at [0-9a-f]{16}: (?:native|builtin)",
]
graphics = re.compile(b"|".join(patterns), re.I)
counts = {}
for line in sys.stdin.buffer:
    match = graphics.search(line)
    if not match:
        continue
    event = match.group().decode("ascii")
    if event.startswith(("STZ-PTR ", "KK-PERF ", "KK-MSL ", "KK-TIMING ", "KK-COST ", "KK-STAGE ", "KK-FLOW ", "KK-PIPE ", "KK-PASS", "MESA-STAT ")):
        print(time.strftime("%F %T"), event, flush=True)
        continue
    n = counts[event] = counts.get(event, 0) + 1
    if n & (n - 1) == 0:
        print(time.strftime("%F %T"), event, "messages=" + str(n), flush=True)
