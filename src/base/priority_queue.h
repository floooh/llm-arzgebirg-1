// LLM maintained
#pragma once
// The item with the lowest key comes first. The items are stored as a binary heap.
#include <stdlib.h>
#include "base/common.h"

typedef struct { float key; int value; } priority_item_t;

typedef struct {
    priority_item_t* items;
    int num, cap;
} priority_queue_t;

static inline void priority_queue_push(priority_queue_t* queue, float key, int value) {
    if (queue->num == queue->cap) {
        queue->cap = queue->cap > 0 ? 2 * queue->cap : 1024;
        queue->items = realloc(queue->items, (size_t)queue->cap * sizeof(priority_item_t));
    }
    int i = queue->num++;
    while (i > 0) {
        const int parent = (i - 1) / 2;
        if (queue->items[parent].key <= key) {
            break;
        }
        queue->items[i] = queue->items[parent];
        i = parent;
    }
    queue->items[i] = (priority_item_t){ key, value };
}

static inline priority_item_t priority_queue_pop(priority_queue_t* queue) {
    const priority_item_t top = queue->items[0];
    const priority_item_t last = queue->items[--queue->num];
    int i = 0;
    while (true) {
        int child = 2 * i + 1;
        if (child >= queue->num) {
            break;
        }
        if (child + 1 < queue->num && queue->items[child + 1].key < queue->items[child].key) {
            child++;
        }
        if (queue->items[child].key >= last.key) {
            break;
        }
        queue->items[i] = queue->items[child];
        i = child;
    }
    queue->items[i] = last;
    return top;
}

static inline void priority_queue_free(priority_queue_t* queue) {
    free(queue->items);
    *queue = (priority_queue_t){ 0 };
}
