/* radio_mem.c - the hosted stack's big DMA buffers in PSRAM (radio_mem.h has the why; the radio image only). */
#include <stdint.h>
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_private/esp_cache_private.h"   /* esp_cache_get_alignment: the line IDF's SDMMC checks against (sdmmc_host_check_buffer_alignment) */
#include "esp_private/gdma_link.h"           /* gdma_new_link_list: put the async_memcpy link items in PSRAM (P4 GDMA is PSRAM-capable) */
#include "radio_mem.h"

static const char *TAG = "radio";
static volatile uint32_t s_ps_n, s_ps_bytes, s_int_n;   /* what the wraps placed (counts since boot, for the log) */

/* -Wl,--wrap: hosted's calls land here; __real_ is its own allocator (internal DMA RAM). */
void *__real_eh_host_port_dma_alloc_aligned(size_t n, size_t alignment);
void *__real_eh_host_port_dma_alloc(size_t n);

static void *to_psram(size_t n, size_t align) {
    size_t line = 0, sz, a;
    if (esp_cache_get_alignment(MALLOC_CAP_SPIRAM, &line) != ESP_OK) line = 0;
    if (!radio_mem_psram(n, align, line, &sz, &a)) return NULL;
    void *p = heap_caps_aligned_alloc(a, sz, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p) { s_ps_n++; s_ps_bytes += sz; }
    return p;
}
void *__wrap_eh_host_port_dma_alloc_aligned(size_t n, size_t alignment) {
    void *p = to_psram(n, alignment);
    if (p) return p;
    s_int_n++;
    return __real_eh_host_port_dma_alloc_aligned(n, alignment);
}
void *__wrap_eh_host_port_dma_alloc(size_t n) {
    void *p = to_psram(n, 4);
    if (p) return p;
    s_int_n++;
    return __real_eh_host_port_dma_alloc(n);
}
/* (eh_host_port_dma_free is heap_caps_free: it frees either kind) */

/* The hosted stack's SDIO transport uses IDF's esp_async_memcpy (M2M GDMA) to move frames. IDF's
 * async_memcpy_gdma.c hard-codes `items_in_ext_mem = false` (a TODO), so every transfer asks for a
 * *contiguous internal DMA* block for the link-list descriptors. On this board the stack leaves only
 * ~3 KB DMA largest, so gdma_new_link_list fails and every RPC (incl. the C6 OTA push) times out. P4's
 * AHB+AXI GDMA are PSRAM-capable (SOC_*_GDMA_SUPPORT_PSRAM=1) and the real allocator already handles the
 * cache sync + non-cached address when items_in_ext_mem=1. So just flip that flag: copy the config (the
 * caller's is const), ask the real function to place items in PSRAM. No descriptor layout is touched. */
esp_err_t __real_gdma_new_link_list(const gdma_link_list_config_t *config, gdma_link_list_handle_t *ret_list);
esp_err_t __wrap_gdma_new_link_list(const gdma_link_list_config_t *config, gdma_link_list_handle_t *ret_list) {
    if (config) {
        gdma_link_list_config_t c = *config;
        c.flags.items_in_ext_mem = 1;
        return __real_gdma_new_link_list(&c, ret_list);
    }
    return __real_gdma_new_link_list(config, ret_list);
}

void radio_mem_log(const char *when) {
    ESP_LOGI(TAG, "mem %s: internal %u KB free (largest %u KB, DMA largest %u KB) | psram %u KB free | hosted DMA buffers: %lu in psram (%lu KB, since boot), %lu internal",
             when, (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
             (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024),
             (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA) / 1024),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
             (unsigned long)s_ps_n, (unsigned long)(s_ps_bytes / 1024), (unsigned long)s_int_n);
}
