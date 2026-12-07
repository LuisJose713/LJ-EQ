#ifndef LJEQ_MAC_STUDIO_ROUTE_H
#define LJEQ_MAC_STUDIO_ROUTE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct LJRoute LJRoute;
// Explicit, bounded audible laboratory session. No automatic startup.
// Profile bytes copied synchronously; HAL work runs on a private worker.
// 1 preflight, 2 starting, 3 processing, 4 stopping, 5 stopped, 6 failed.
LJRoute* ljroute_start(const char* profile,uint32_t size);
uint64_t ljroute_submit(LJRoute*,const char* profile,uint32_t size);
uint32_t ljroute_status(const LJRoute*);
uint64_t ljroute_processed(const LJRoute*);
void ljroute_stop(LJRoute*);
void ljroute_destroy(LJRoute*);
#ifdef __cplusplus
}
#endif
#endif
