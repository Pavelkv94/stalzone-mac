/* Included only by the two translation units that allocate these objects.
 * Keep the original structs first so other KK objects need no ABI changes. */
struct paged_cmd {
   struct kk_cmd_buffer base;
   struct kk_bo *active_oq;
   struct kk_bo *bound_oq;
};

struct paged_pool {
   struct kk_query_pool base;
   struct kk_bo *overflow;
};

static inline struct paged_cmd *
paged_cmd(struct kk_cmd_buffer *cmd)
{
   return (struct paged_cmd *)cmd;
}

static inline struct paged_pool *
paged_pool(struct kk_query_pool *pool)
{
   return (struct paged_pool *)pool;
}
