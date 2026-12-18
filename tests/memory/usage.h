#include <malloc/malloc.h>
#include <stdint.h>

static inline int64_t live_bytes(void) {
    malloc_statistics_t stats;
    malloc_zone_statistics(NULL, &stats);
    return stats.size_in_use;
}
