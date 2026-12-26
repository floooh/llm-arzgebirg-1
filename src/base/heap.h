// LLM maintained
#pragma once
// A binary heap, the item with the lowest key comes first.
#include <stdlib.h>
#include "base/common.h"

typedef struct { float key; int value; } heap_item_t;

typedef struct {
    heap_item_t* items;
    int num, cap;
} heap_t;

static inline void heap_push(heap_t* heap, float key, int value) {
    if (heap->num == heap->cap) {
        heap->cap = heap->cap > 0 ? 2 * heap->cap : 1024;
        heap->items = realloc(heap->items, (size_t)heap->cap * sizeof(heap_item_t));
    }
    int i = heap->num++;
    while (i > 0) {
        const int parent = (i - 1) / 2;
        if (heap->items[parent].key <= key) {
            break;
        }
        heap->items[i] = heap->items[parent];
        i = parent;
    }
    heap->items[i] = (heap_item_t){ key, value };
}

static inline heap_item_t heap_pop(heap_t* heap) {
    const heap_item_t top = heap->items[0];
    const heap_item_t last = heap->items[--heap->num];
    int i = 0;
    while (true) {
        int child = 2 * i + 1;
        if (child >= heap->num) {
            break;
        }
        if (child + 1 < heap->num && heap->items[child + 1].key < heap->items[child].key) {
            child++;
        }
        if (heap->items[child].key >= last.key) {
            break;
        }
        heap->items[i] = heap->items[child];
        i = child;
    }
    heap->items[i] = last;
    return top;
}

static inline void heap_free(heap_t* heap) {
    free(heap->items);
    *heap = (heap_t){ 0 };
}
