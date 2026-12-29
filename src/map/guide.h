// LLM maintained
#pragma once
// Short texts for visitors about the places on the map, in UTF-8 and in the current language. The sources are in
// docs/spec/places.md.

// 0: there's no text for this name
const char* guide_place(const char* name);
// the church of this town or village
const char* guide_church(const char* place);
const char* guide_castle(void);
const char* guide_landmark(const char* name);
// the charcoal kilns have different texts, any number is possible
const char* guide_kiln(int index);
// there's always a text, but only a general one for most rocks
const char* guide_rock(const char* name);
