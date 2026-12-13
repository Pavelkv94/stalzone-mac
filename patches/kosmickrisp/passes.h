/* Encoder/pass counters for --flowpass. Aggregates only: no addresses of game data, no payloads.
 * Return addresses are logged as offsets inside libvulkan_kosmickrisp.dylib (driver code), to be
 * symbolized offline with atos. */
#pragma once
#include <stdint.h>

enum stalzone_pass_kind {
   PASS_RENDER,          /* render encoders started */
   PASS_COMPUTE,         /* compute encoders started */
   PASS_SPLIT_COMPUTE,   /* render pass split because compute work was needed inside it */
   PASS_SPLIT_BARRIER,   /* render pass split by vkCmdPipelineBarrier2 */
   PASS_BARRIER_INTRA,   /* barrier kept inside the render encoder */
   PASS_DRAW,            /* draw calls */
   PASS_UNROLL,          /* draws that need the unroll (compute) path */
   /* why the draw is unrolled (first matching reason, in requires_unroll() order) */
   PASS_U_FAN, PASS_U_INDEX8, PASS_U_INDEX_PROMOTE, PASS_U_ROBUST, PASS_U_RESTART, PASS_U_FLAT,
   /* unrolled draws by topology and index size */
   PASS_U_TRIS, PASS_U_STRIP, PASS_U_OTHER_PRIM, PASS_U_NONINDEXED, PASS_U_IDX16, PASS_U_IDX32,
   PASS_KIND_COUNT
};

void stalzone_pass_hit(enum stalzone_pass_kind kind, void *caller);
void stalzone_passes_report(unsigned frames);
#define PASS_HIT(kind) stalzone_pass_hit(kind, __builtin_return_address(0))
#define PASS_INC(kind) stalzone_pass_hit(kind, 0)
