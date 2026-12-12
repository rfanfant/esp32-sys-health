#pragma once
// Just enough of Arduino and ESP-IDF to compile sys_health.h on a PC. The heap
// functions are defined by the test, which decides what they see.
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RTC_NOINIT_ATTR
#define MALLOC_CAP_8BIT      (1 << 2)
#define MALLOC_CAP_SPIRAM    (1 << 10)
#define MALLOC_CAP_INTERNAL  (1 << 11)

typedef enum {
    ESP_RST_UNKNOWN, ESP_RST_POWERON, ESP_RST_EXT, ESP_RST_SW, ESP_RST_PANIC, ESP_RST_INT_WDT,
    ESP_RST_TASK_WDT, ESP_RST_WDT, ESP_RST_DEEPSLEEP, ESP_RST_BROWNOUT, ESP_RST_SDIO
} esp_reset_reason_t;
typedef void* TaskHandle_t;

// Same fields as ESP-IDF's multi_heap.h.
typedef struct {
    size_t total_free_bytes, total_allocated_bytes, largest_free_block, minimum_free_bytes;
    size_t allocated_blocks, free_blocks, total_blocks;
} multi_heap_info_t;

size_t heap_caps_get_free_size(uint32_t caps);
size_t heap_caps_get_minimum_free_size(uint32_t caps);
size_t heap_caps_get_largest_free_block(uint32_t caps);
void   heap_caps_get_info(multi_heap_info_t* info, uint32_t caps);

// A critical section, as far as a PC test needs it: how deep we are in one.
// While it is above zero no other task can run.
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
extern int g_fakeCritDepth;
#define portENTER_CRITICAL(m) do { (void)(m); g_fakeCritDepth++; } while (0)
#define portEXIT_CRITICAL(m)  do { (void)(m); g_fakeCritDepth--; } while (0)

static inline esp_reset_reason_t esp_reset_reason() { return ESP_RST_POWERON; }
static inline int64_t  esp_timer_get_time() { return 0; }
static inline uint32_t millis() { return 0; }
static inline uint32_t uxTaskGetStackHighWaterMark(TaskHandle_t) { return 4096; }
