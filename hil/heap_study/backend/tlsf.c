/** @file tlsf.c
 * @brief Benchmark adapter for unmodified Matthew Conte TLSF 3.1.
 */
#include "industry_backend/adapter.h"
#include "rtos_port.h"

#include "industry_backend/upstream/tlsf.c"

enum {
    INDUSTRY_TLSF_ARENA_SIZE = 32U * 1024U,
    INDUSTRY_TLSF_ALIGNMENT = 8U
};

static _Alignas(INDUSTRY_TLSF_ALIGNMENT)
uint8_t s_industry_tlsf_arena[INDUSTRY_TLSF_ARENA_SIZE] HEAP_STUDY_ARENA;
static tlsf_t s_industry_tlsf;

const void *industry_heap_arena(void)
{
    return s_industry_tlsf_arena;
}

bool industry_heap_init(void)
{
    const size_t metadata_size = tlsf_size();
    if (metadata_size >= sizeof(s_industry_tlsf_arena)) {
        return false;
    }

    s_industry_tlsf = tlsf_create(s_industry_tlsf_arena);
    if (s_industry_tlsf == NULL) {
        return false;
    }

    if (tlsf_add_pool(s_industry_tlsf, s_industry_tlsf_arena + metadata_size,
                      sizeof(s_industry_tlsf_arena) - metadata_size) == NULL) {
        s_industry_tlsf = NULL;
        return false;
    }
    return true;
}

void *industry_heap_alloc(uint32_t size)
{
    if (s_industry_tlsf == NULL || size == 0U || size >= sizeof(s_industry_tlsf_arena)) {
        return NULL;
    }

    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();
    void *const address = tlsf_memalign(s_industry_tlsf, INDUSTRY_TLSF_ALIGNMENT, (size_t)size);
    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
    return address;
}

void industry_heap_free(void *address)
{
    if (address == NULL) {
        return;
    }

    const uint32_t mask = RTOS_PORT_ENTER_LOCAL_CRITICAL();
    tlsf_free(s_industry_tlsf, address);
    RTOS_PORT_EXIT_LOCAL_CRITICAL(mask);
}
