// LLM maintained
#pragma once
// What the animals sound like: the song of a robin, or the chirping of a grasshopper. Knows nothing about places.
#include "base/rng.h"

// Only species which live in the Ore Mountains and can be heard at the end of August, see "Animals" in
// docs/spec/sound.md.
typedef enum {
    // insects
    ANIMAL_BOW_WINGED,          // Chorthippus biguttulus, Nachtigall-Grashüpfer
    ANIMAL_MEADOW_GRASSHOPPER,  // Pseudochorthippus parallelus, Gemeiner Grashüpfer
    ANIMAL_GREEN_GRASSHOPPER,   // Omocestus viridulus, Bunter Grashüpfer
    ANIMAL_BUSH_CRICKET,        // Tettigonia cantans, Zwitscherschrecke
    // birds
    ANIMAL_ROBIN,               // Rotkehlchen
    ANIMAL_WREN,                // Zaunkönig
    ANIMAL_CHIFFCHAFF,          // Zilpzalp
    ANIMAL_COAL_TIT,            // Tannenmeise
    ANIMAL_GREAT_TIT,           // Kohlmeise
    ANIMAL_NUTHATCH,            // Kleiber
    ANIMAL_CHAFFINCH,           // Buchfink, only its call
    ANIMAL_YELLOWHAMMER,        // Goldammer
    ANIMAL_SKYLARK,             // Feldlerche
    ANIMAL_BUZZARD,             // Mäusebussard
    ANIMAL_RAVEN,               // Kolkrabe
    ANIMAL_JAY,                 // Eichelhäher
    ANIMAL_BLACK_WOODPECKER,    // Schwarzspecht
    ANIMAL_WOOD_PIGEON,         // Ringeltaube
    ANIMAL_GREY_WAGTAIL,        // Gebirgsstelze
    ANIMAL_SPARROW,             // Haussperling
    ANIMAL_TAWNY_OWL,           // Waldkauz
    NUM_ANIMALS,
} animal_t;
#define FIRST_BIRD (ANIMAL_ROBIN)

// A tone or a noise whose pitch moves along a curve.
typedef struct {
    float start, length;        // in seconds
    float pitch[3];             // in Hz: at the start, in the middle, at the end
    float gain;                 // 0 to 1
    float attack, release;      // share of the length
    float vibrato, vibrato_depth;   // in Hz, in octaves
    // The volume goes up and down: how often in a second, and how much (0 to 1). The second one is for the fast
    // strokes of insects.
    float pulse, pulse_depth, buzz, buzz_depth;
    int overtones;              // 0: a pure tone
    float falloff;              // from one overtone to the next one
    float formant;              // in Hz, overtones close to it are louder, 0: none
    float noise;                // 0: a tone, 1: only noise around the formant or 'pitch'
    float width;                // of the noise, in octaves
} syllable_t;

#define CALL_MAX_SYLLABLES (256)
typedef struct {
    syllable_t syllables[CALL_MAX_SYLLABLES];   // in the order of their start, they can overlap
    int num;
    float length;               // in seconds
} call_t;

// Each call is a bit different.
void call_create(call_t* call, animal_t animal, rng_t* rng);
// Adds the samples of a call, one channel. Returns how many there were, at most 'num'. For tools/sounddump.c.
int call_render(const call_t* call, float* samples, int num, int rate);
const char* animal_name(animal_t animal);
