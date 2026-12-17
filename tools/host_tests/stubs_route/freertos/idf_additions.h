#ifndef STUB_FREERTOS_IDF_ADDITIONS_H
#define STUB_FREERTOS_IDF_ADDITIONS_H
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
BaseType_t xTaskCreateWithCaps(TaskFunction_t fn, const char *name, uint32_t stack,
                              void *arg, UBaseType_t prio, TaskHandle_t *handle, uint32_t caps);
void vTaskDeleteWithCaps(TaskHandle_t t);
#endif
