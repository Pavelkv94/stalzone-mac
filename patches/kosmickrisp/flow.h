#pragma once
#include <stdint.h>
enum flow_caller { FLOW_INTERNAL, FLOW_SEM, FLOW_FENCE, FLOW_IDLE };
extern _Thread_local enum flow_caller flow_source;
extern _Thread_local unsigned flow_submitter;
extern unsigned flow_pending;
static inline void flow_restore(enum flow_caller *old) { flow_source = *old; }
#define FLOW_SOURCE(source) \
   enum flow_caller flow_prev __attribute__((cleanup(flow_restore))) = flow_source; \
   flow_source = source

void flow_wait(unsigned kind, int complete, unsigned outstanding, int latest,
               uint64_t elapsed);
void flow_start(void);
void flow_done(void);
void flow_report(int report);
