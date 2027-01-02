// LLM maintained
#pragma once
// Plays the sounds of the landscape, see soundscape.h.
#include "sound/soundscape.h"

// Nothing else happens if there's no sound device. A browser only plays after the first click.
void sound_init(void);
// Call it in each frame. 'volume': 0 to 1, for instance 0 while the picture is black.
void sound_update(const sound_frame_t* frame, float volume);
// Nothing can be heard any more, also not from the samples which are still queued. Before a very slow frame, this must
// be true: a browser repeats the last samples until the frame is complete.
bool sound_is_silent(void);
// The browser still waits for a click or a key.
bool sound_is_waiting(void);
void sound_shutdown(void);
