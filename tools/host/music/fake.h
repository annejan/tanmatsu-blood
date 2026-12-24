// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Enough of FreeRTOS and ESP-IDF on pthreads for musictest.c.
#pragma once
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

typedef pthread_mutex_t* SemaphoreHandle_t;
typedef struct {
    pthread_mutex_t m;
    pthread_cond_t  c;
    uint32_t        n;
} fake_task_t;
typedef fake_task_t* TaskHandle_t;
extern _Thread_local fake_task_t* fake_self;

#define portMAX_DELAY    0xffffffffu
#define pdTRUE           1
#define pdPASS           1
#define pdMS_TO_TICKS(x) (x)

static inline SemaphoreHandle_t xSemaphoreCreateMutex(void)
{
    SemaphoreHandle_t m = malloc(sizeof(*m));
    pthread_mutex_init(m, NULL);
    return m;
}
#define xSemaphoreTake(m, t) pthread_mutex_lock(m)
#define xSemaphoreGive(m)    pthread_mutex_unlock(m)

int      xTaskCreatePinnedToCore(void (*f)(void*), const char* n, int s, void* a, int p, TaskHandle_t* h, int c);
void     xTaskNotifyGive(TaskHandle_t t);
uint32_t ulTaskNotifyTake(int clear, uint32_t ms);
#define vTaskDelay(ms) usleep((ms) * 100)  // a tenth, as in musictest.c

#define heap_caps_malloc(n, caps)           malloc(n)
#define heap_caps_aligned_alloc(a, n, caps) aligned_alloc(a, n)
#define MALLOC_CAP_SPIRAM                   0
#define MALLOC_CAP_DMA                      0
#define ESP_LOGI(tag, f, ...)               printf("I %s: " f "\n", tag, ##__VA_ARGS__)
#define ESP_LOGW(tag, f, ...)               printf("W %s: " f "\n", tag, ##__VA_ARGS__)
#define ESP_LOGE(tag, f, ...)               printf("E %s: " f "\n", tag, ##__VA_ARGS__)
#define TPK_AUDIO_SAMPLE_RATE               44100

static inline int64_t esp_timer_get_time(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000LL + t.tv_nsec / 1000;
}
