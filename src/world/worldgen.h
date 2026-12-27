// LLM maintained
#pragma once
// Creates the world in many small steps, so that the progress can be drawn in between.
#include "world/world.h"

typedef struct {
    const char* task;       // one or two words
    char detail[80];        // UTF-8. At most 36 characters fit on a phone
} worldgen_text_t;

// returns false when done
bool worldgen_step(void);
float worldgen_progress(void);              // 0 to 1
worldgen_text_t worldgen_next(void);        // what the next step will do
// Returns true if the last step has finished a task, `text` is the result of the whole task.
bool worldgen_result(worldgen_text_t* text);
