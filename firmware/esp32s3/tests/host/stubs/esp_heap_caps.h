#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#define MALLOC_CAP_8BIT     (1U << 2)
#define MALLOC_CAP_SPIRAM   (1U << 10)
#define MALLOC_CAP_INTERNAL (1U << 11)
void *heap_caps_malloc(size_t size, uint32_t caps);
void heap_caps_free(void *ptr);
size_t heap_caps_get_free_size(uint32_t caps);
size_t heap_caps_get_total_size(uint32_t caps);
size_t heap_caps_get_minimum_free_size(uint32_t caps);
size_t heap_caps_get_largest_free_block(uint32_t caps);
bool heap_caps_check_integrity(uint32_t caps, bool print_errors);
