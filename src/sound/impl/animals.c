// LLM maintained
//
// Each species has its own grid, the cells are as large as the territory of one animal. Everything about an animal
// follows from the hash of its cell: if it exists, its place, and the times when it sings. So nothing has to be stored,
// and a bird is still in the same tree when the player comes back.
//
// Only calls which can be heard become a voice.
//
#include <assert.h>
#include "sound/impl/animals.h"
#include "sound/impl/space.h"
#include "sound/impl/voice.h"
#include "base/noise.h"
#include "world/ground.h"
#include "world/heightmap.h"
#include "world/landcover.h"

#define MAX_VOICES (40)
#define INTERVAL (0.1f)         // in seconds, between two looks at all animals
#define JUMP_DIST (60.0f)       // the player is at another place, and the calls there have already started
#define FULL_SCALE (76.0f)      // the loudest sample is as loud as this, in dB
#define BIRDS_LOUDER (6.0f)     // in dB, with their natural loudness they are lost next to wind and water
#define THRESHOLD (14.0f)       // in dB, anything below can't be heard
#define FADE_TIME (0.15f)
#define START_TIME (100.0f)     // so that there are also calls which have started before the program

// how much an animal sings at different times of the day, 0 to 1
typedef struct { float night, dawn, day, dusk; } activity_t;

typedef struct {
    float cell;                 // size of the territory in meters
    float range;                // how far it can be heard
    int tries;                  // it looks for a good place at so many positions in its territory
    float height;               // above the ground, below 0: in the crown of a tree
    float shy;                  // it's quiet when somebody is closer
    float loudness;             // in dB, at a distance of 1 m
    float period, jitter;       // seconds from one call to the next one, and the part of it which is random
    int bout;                   // number of calls, afterwards it's quiet for the same time or longer
    activity_t activity;
} habit_t;

static const habit_t habits[NUM_ANIMALS] = {
    //                            CELL  RANGE TRY HEIGHT SHY  dB   PERIOD JIT BOUT  NIGHT DAWN  DAY   DUSK
    [ANIMAL_BOW_WINGED] =         { 6,    26, 1,  0.1f, 1.6f, 65,  12.0f, 0.3f, 5, { 0.00f, 0.00f, 0.70f, 0.10f } },
    [ANIMAL_MEADOW_GRASSHOPPER] = { 4,    22, 1,  0.1f, 1.6f, 62,   6.0f, 0.5f, 6, { 0.00f, 0.00f, 0.70f, 0.15f } },
    [ANIMAL_GREEN_GRASSHOPPER] =  { 9,    26, 1,  0.1f, 1.6f, 61,  30.0f, 0.3f, 2, { 0.00f, 0.00f, 0.55f, 0.05f } },
    [ANIMAL_BUSH_CRICKET] =       { 24,   70, 3,  0.8f, 2.5f, 65,  30.0f, 0.1f, 6, { 0.60f, 0.00f, 0.08f, 0.80f } },
    [ANIMAL_ROBIN] =              { 62,   90, 8, -0.4f, 5.0f, 78,   7.5f, 0.4f, 9, { 0.00f, 0.80f, 0.20f, 0.85f } },
    [ANIMAL_WREN] =               { 90,  100, 6,  1.0f, 5.0f, 84,  12.0f, 0.4f, 5, { 0.00f, 0.45f, 0.22f, 0.15f } },
    [ANIMAL_CHIFFCHAFF] =         { 90,  110, 10, -0.9f, 5.0f, 79,  10.0f, 0.3f, 6, { 0.00f, 0.55f, 0.28f, 0.05f } },
    [ANIMAL_COAL_TIT] =           { 55,   85, 4, -0.9f, 4.0f, 76,   7.0f, 0.5f, 5, { 0.00f, 0.40f, 0.25f, 0.05f } },
    [ANIMAL_GREAT_TIT] =          { 85,   95, 10, -0.7f, 4.0f, 80,   9.0f, 0.5f, 5, { 0.00f, 0.35f, 0.20f, 0.05f } },
    [ANIMAL_NUTHATCH] =           { 95,  115, 3, -0.8f, 6.0f, 84,   8.0f, 0.5f, 4, { 0.00f, 0.40f, 0.25f, 0.05f } },
    [ANIMAL_CHAFFINCH] =          { 60,   80, 8, -0.7f, 4.0f, 77,   5.0f, 0.6f, 6, { 0.00f, 0.25f, 0.20f, 0.20f } },
    [ANIMAL_YELLOWHAMMER] =       { 95,  120, 12, 2.5f, 8.0f, 80,  11.0f, 0.4f, 7, { 0.00f, 0.50f, 0.50f, 0.25f } },
    [ANIMAL_SKYLARK] =            { 170, 190, 1, 45.0f, 9.0f, 86,  11.4f, 0.0f, 9, { 0.00f, 0.55f, 0.45f, 0.05f } },
    [ANIMAL_BUZZARD] =            { 650, 650, 2, 70.0f, 9.0f, 92,  14.0f, 0.5f, 5, { 0.00f, 0.05f, 0.35f, 0.05f } },
    [ANIMAL_RAVEN] =              { 800, 800, 2, 40.0f, 9.0f, 92,  16.0f, 0.6f, 3, { 0.00f, 0.25f, 0.20f, 0.15f } },
    [ANIMAL_JAY] =                { 260, 170, 3, -0.6f, 9.0f, 86,  14.0f, 0.7f, 2, { 0.00f, 0.20f, 0.18f, 0.10f } },
    [ANIMAL_BLACK_WOODPECKER] =   { 480, 380, 3, -0.6f, 9.0f, 89,  15.0f, 0.5f, 3, { 0.00f, 0.25f, 0.15f, 0.15f } },
    [ANIMAL_WOOD_PIGEON] =        { 190, 170, 3, -0.8f, 9.0f, 76,  40.0f, 0.5f, 2, { 0.00f, 0.20f, 0.11f, 0.11f } },
    [ANIMAL_GREY_WAGTAIL] =       { 140,  80, 9,  0.3f, 7.0f, 84,   9.0f, 0.6f, 4, { 0.00f, 0.30f, 0.30f, 0.10f } },
    [ANIMAL_SPARROW] =            { 40,   70, 5,  3.0f, 4.0f, 76,   6.0f, 0.5f, 9, { 0.00f, 0.25f, 0.20f, 0.20f } },
    [ANIMAL_TAWNY_OWL] =          { 420, 450, 3, -0.7f, 9.0f, 85,  32.0f, 0.6f, 4, { 0.50f, 0.00f, 0.00f, 0.10f } },
};

typedef struct {
    bool active;
    animal_t animal;
    vec3_t pos;
    voice_t voice;
    direction_t direction;
    stereo_t gain, target;
    float echo, echo_target;
    float factor;               // for the lowpass
    float low[2];
} singer_t;

static struct {
    float rate;
    float last;                 // time of the last look at all animals
    vec3_t last_eye;
    bool started;
    singer_t singers[MAX_VOICES];
} state;

void animals_init(float rate) {
    state.rate = rate;
    state.started = false;
    for (int i = 0; i < MAX_VOICES; i++) {
        state.singers[i].active = false;
    }
}

//=== places ===================================================================
typedef struct {
    land_info_t land;
    float forest;               // 0 to 1: how closed it is here
    float around;               // the same for the surroundings
    float border;               // 1: at the edge of a forest
    float conifers;
    float altitude;             // in meters above the sea
} site_t;

static site_t find_site(float x, float z) {
    float around = 0.0f;
    for (int i = 0; i < 6; i++) {
        const float a = step_angle(i, 6);
        around += smooth(0.25f, 0.65f, landcover_forest(x + 32.0f * cosf(a), z + 32.0f * sinf(a))) / 6.0f;
    }
    const float ground = heightmap_sample(x, z);
    const land_info_t land = landcover_info(x, z);
    return (site_t){
        .land = land,
        .forest = smooth(0.25f, 0.65f, land.forest),
        .around = around,
        .border = 4.0f * around * (1.0f - around),
        .conifers = landcover_conifers(x, z, ground),
        .altitude = heightmap_altitude(ground),
    };
}

static bool is_field(land_type_t type) {
    return type >= LAND_RYE && type <= LAND_FALLOW;
}

// Grasshoppers need sun and grass. Each species likes another kind of meadow.
static float insect_share(animal_t animal, const site_t* s) {
    const land_type_t type = s->land.type;
    const float sun = (1.0f - s->forest) * smooth(0.7f, 0.2f, s->around);
    const bool meadow = type == LAND_MEADOW, pasture = type == LAND_PASTURE, fallow = type == LAND_FALLOW;
    const bool wild = type == LAND_WILD || type == LAND_CLEARED;
    if (s->land.stream < 0.5f || s->land.road < 0.0f) {
        return 0.0f;
    }
    switch (animal) {
        case ANIMAL_BOW_WINGED: {
            // dry and warm
            const float dry = 0.6f + 0.4f * sat(3.0f * s->land.slope) * s->land.sun;
            const float share = pasture || fallow ? 0.7f : meadow ? 0.45f : type == LAND_STUBBLE ? 0.25f : 0.0f;
            return sun * dry * share * smooth(850.0f, 650.0f, s->altitude);
        }
        case ANIMAL_MEADOW_GRASSHOPPER:
            return sun * (meadow ? 0.75f : pasture ? 0.55f : fallow || wild ? 0.45f : is_field(type) ? 0.08f : 0.0f);
        case ANIMAL_GREEN_GRASSHOPPER:
            // cool and moist mountain meadows
            return sun * (meadow ? 0.7f : pasture || wild ? 0.45f : 0.0f) * smooth(420.0f, 620.0f, s->altitude);
        default:
            // the bush cricket sits in high herbs, grain and bushes
            return smooth(0.8f, 0.3f, s->around)
                * (type == LAND_RYE || type == LAND_OATS || type == LAND_CLEARED ? 0.6f
                : type == LAND_GARDEN || s->land.hedge > 0.3f ? 0.6f : meadow || fallow ? 0.3f : 0.0f);
    }
}

// Most species don't live in every forest which would be good enough for them. So each part of the land, a few hundred
// meters wide, has its own birds.
static float region(animal_t animal, float x, float z) {
    return smooth(-0.28f, -0.12f, noise2(x / 420.0f, z / 420.0f, 940 + (int)animal));
}

// A bird looks at several places, so a small value doesn't make it rare. It has to be 0 where the species doesn't live.
//
// Most birds live where trees or bushes are next to open land: at the edges of forests and in hedges. The inside of a
// forest and the open fields only have a few.
static float bird_share(animal_t animal, const site_t* s, float x, float z) {
    const land_type_t type = s->land.type;
    const bool is_village = type == LAND_YARD || type == LAND_GARDEN;
    const bool is_grass = type == LAND_MEADOW || type == LAND_PASTURE;
    const float open = smooth(0.25f, 0.05f, s->forest);
    // the inside of the forest, and the first 30 meters of it, or a small piece of forest
    const float deep = s->forest * smooth(0.75f, 0.95f, s->around);
    const float edge = s->forest * smooth(0.85f, 0.6f, s->around);
    const float hedge = s->land.hedge > 0.3f ? open : 0.0f;
    const float spruce = smooth(0.55f, 0.75f, s->conifers), beech = smooth(0.5f, 0.3f, s->conifers);
    // bushes and trees with leaves
    const float bushes = fmaxf(hedge, edge * (1.0f - spruce));
    const float here = region(animal, x, z);
    switch (animal) {
        case ANIMAL_ROBIN: return here * fmaxf(0.9f * fmaxf(edge, bushes), 0.06f * deep);
        case ANIMAL_WREN: return fmaxf(s->land.stream < 7.0f ? 0.9f * s->forest : 0.0f, here * 0.3f * bushes);
        case ANIMAL_CHIFFCHAFF: return here * 0.9f * bushes;
        case ANIMAL_COAL_TIT: return here * spruce * fmaxf(0.9f * edge, 0.25f * deep);
        case ANIMAL_GREAT_TIT: return fmaxf(type == LAND_GARDEN ? 0.6f : 0.0f, here * 0.9f * bushes);
        case ANIMAL_NUTHATCH: return here * beech * fmaxf(0.7f * edge, 0.35f * deep);
        case ANIMAL_CHAFFINCH: return here * fmaxf(0.9f * fmaxf(edge, bushes), 0.15f * deep * (1.0f - 0.7f * spruce));
        case ANIMAL_YELLOWHAMMER: return here * 0.9f * hedge;
        case ANIMAL_SKYLARK: return s->around < 0.1f ? is_field(type) ? 0.35f : is_grass ? 0.25f : 0.0f : 0.0f;
        case ANIMAL_BUZZARD: return 0.6f * open * smooth(0.1f, 0.5f, s->border);
        case ANIMAL_RAVEN: return 0.2f * deep;
        case ANIMAL_JAY: return here * 0.6f * s->forest * (1.0f - spruce);
        case ANIMAL_BLACK_WOODPECKER: return here * 0.5f * deep;
        case ANIMAL_WOOD_PIGEON: return here * 0.5f * edge;
        case ANIMAL_GREY_WAGTAIL: return s->land.stream < 1.0f ? open : 0.0f;
        case ANIMAL_SPARROW: return is_village ? 0.8f : 0.0f;
        case ANIMAL_TAWNY_OWL: return here * 0.7f * s->forest * beech;
        default: return 0.0f;
    }
}

// Returns false if nothing lives in this cell.
static bool find_animal(animal_t animal, int cx, int cz, uint32_t id, vec3_t* pos) {
    const habit_t* h = &habits[animal];
    for (int i = 0; i < h->tries; i++) {
        const float x = ((float)cx + hash_float(hash_u32(id + 10u + 3u * (uint32_t)i))) * h->cell;
        const float z = ((float)cz + hash_float(hash_u32(id + 11u + 3u * (uint32_t)i))) * h->cell;
        const site_t site = find_site(x, z);
        const float share = animal < FIRST_BIRD ? insect_share(animal, &site) : bird_share(animal, &site, x, z);
        if (hash_float(hash_u32(id + 12u + 3u * (uint32_t)i)) < share) {
            const float height = h->height < 0.0f ? fmaxf(-h->height * site.land.canopy, 1.5f) : h->height;
            *pos = vec3(x, ground_height(x, z) + height, z);
            return true;
        }
    }
    return false;
}

//=== times ====================================================================
static float find_activity(animal_t animal, const sound_frame_t* f) {
    const activity_t* a = &habits[animal].activity;
    static const float hours[10] = { 0.0f, 4.2f, 5.0f, 7.5f, 9.0f, 17.0f, 18.2f, 19.3f, 20.3f, 24.0f };
    const float values[10] = {
        a->night, a->night, a->dawn, a->dawn, a->day, a->day, a->dusk, a->dusk, a->night, a->night,
    };
    int i = 0;
    while (i < 8 && f->hour > hours[i + 1]) {
        i++;
    }
    const float value = mix(values[i], values[i + 1], sat((f->hour - hours[i]) / (hours[i + 1] - hours[i])));
    if (animal == ANIMAL_BUSH_CRICKET) {
        return value * (1.0f - 0.5f * f->fog);
    }
    // grasshoppers wait for the sun
    const bool is_insect = animal < FIRST_BIRD;
    const float clouds = is_insect ? 0.85f : 0.35f, often = is_insect ? 1.0f : soundscape_params()->bird_calls;
    return often * value * (1.0f - clouds * f->weather * f->weather) * (1.0f - clouds * f->fog);
}

// Returns the time when a call starts between 'from' and 'to' (the last one), or -1.
static float find_start(animal_t animal, uint32_t id, float from, float to, float activity, uint32_t* seed) {
    const habit_t* h = &habits[animal];
    const float phase = hash_float(hash_u32(id + 1u)) * h->period;
    for (int k = (int)floorf((to + phase) / h->period); k >= 0; k--) {
        const uint32_t hash = hash2((int)id, k);
        const float start = ((float)k + h->jitter * hash_float(hash)) * h->period - phase;
        if ((float)(k + 1) * h->period - phase <= from) {
            break;
        }
        if (start > from && start <= to && hash_float(hash3((int)id, k / h->bout, 2)) < activity) {
            *seed = hash_u32(hash);
            return start;
        }
    }
    return -1.0f;
}

//=== voices ===================================================================
static float received(const habit_t* h, float dist) {
    return h->loudness - 20.0f * log10f(fmaxf(dist, 1.0f));
}

static void aim(singer_t* s, const sound_frame_t* f) {
    const habit_t* h = &habits[s->animal];
    s->direction = space_direction(f->eye, f->yaw, s->pos);
    const float dist = s->direction.distance;
    // it's softer when somebody comes too close, and when it gets too far away
    const float louder = s->animal < FIRST_BIRD ? 0.0f : BIRDS_LOUDER;
    const float gain = db_to_gain(received(h, dist) + louder - FULL_SCALE) * smooth(0.7f * h->shy, h->shy, dist)
        * smooth(1.15f * h->range, 0.85f * h->range, dist);
    s->target = (stereo_t){ gain * s->direction.pan.left, gain * s->direction.pan.right };
    // the echo stays as loud when a bird is far away, and insects are too soft for it
    s->echo_target = s->animal < FIRST_BIRD ? 0.0f : gain * vm_clamp(dist / 60.0f, 0.12f, 1.0f);
    s->factor = lowpass_factor(space_cutoff(&s->direction), state.rate);
}

static void start_call(animal_t animal, vec3_t pos, uint32_t seed, float time, const sound_frame_t* f) {
    for (int i = 0; i < MAX_VOICES; i++) {
        singer_t* s = &state.singers[i];
        if (s->active) {
            continue;
        }
        rng_t rng = rng_init(seed);
        call_create(&s->voice.call, animal, &rng);
        if (time >= s->voice.call.length) {
            return;
        }
        voice_start(&s->voice, time, seed, state.rate);
        s->active = true;
        s->animal = animal;
        s->pos = pos;
        s->low[0] = s->low[1] = 0.0f;
        aim(s, f);
        // a call which has already started fades in
        s->gain = time > 0.2f ? (stereo_t){ 0 } : s->target;
        s->echo = time > 0.2f ? 0.0f : s->echo_target;
        return;
    }
}

static void look_for(animal_t animal, const sound_frame_t* f, float from) {
    const habit_t* h = &habits[animal];
    const float activity = find_activity(animal, f);
    if (activity <= 0.0f) {
        return;
    }
    const int x0 = (int)floorf((f->eye.x - h->range) / h->cell), x1 = (int)floorf((f->eye.x + h->range) / h->cell);
    const int z0 = (int)floorf((f->eye.z - h->range) / h->cell), z1 = (int)floorf((f->eye.z + h->range) / h->cell);
    for (int z = z0; z <= z1; z++) {
        for (int x = x0; x <= x1; x++) {
            const uint32_t id = hash3(x, z, 700 + (int)animal);
            uint32_t seed = 0;
            // this is the cheap test, it rules out nearly everything
            const float start = find_start(animal, id, from, f->time, activity, &seed);
            vec3_t pos;
            if (start < 0.0f || !find_animal(animal, x, z, id, &pos)) {
                continue;
            }
            const float dist = vm_distance(pos, f->eye);
            if (dist > h->shy && dist < h->range && received(h, dist) > THRESHOLD) {
                start_call(animal, pos, seed, f->time - start, f);
            }
        }
    }
}

void animals_update(const sound_frame_t* frame) {
    sound_frame_t shifted = *frame;
    shifted.time += START_TIME;
    const sound_frame_t* f = &shifted;
    const bool jump = !state.started || vm_distance(f->eye, state.last_eye) > JUMP_DIST || f->time < state.last;
    if (jump) {
        for (int i = 0; i < MAX_VOICES; i++) {
            state.singers[i].active = false;
        }
    }
    for (int i = 0; i < MAX_VOICES; i++) {
        if (state.singers[i].active) {
            aim(&state.singers[i], f);
        }
    }
    state.last_eye = f->eye;
    if (!jump && f->time - state.last < INTERVAL) {
        return;
    }
    const float from = jump ? f->time - 30.0f : state.last;
    for (int i = 0; i < NUM_ANIMALS; i++) {
        look_for((animal_t)i, f, from);
    }
    state.last = f->time;
    state.started = true;
}

static void render_singer(singer_t* s, block_t* out) {
    float samples[BLOCK_SIZE];
    s->active = voice_render(&s->voice, samples);
    const float a = dampf(1.0f / FADE_TIME, (float)BLOCK_SIZE / state.rate) / (float)BLOCK_SIZE;
    const stereo_t step = { a * (s->target.left - s->gain.left), a * (s->target.right - s->gain.right) };
    const float echo_step = a * (s->echo_target - s->echo);
    for (int i = 0; i < BLOCK_SIZE; i++) {
        s->low[0] += s->factor * (samples[i] - s->low[0]);
        s->low[1] += s->factor * (s->low[0] - s->low[1]);
        s->gain.left += step.left;
        s->gain.right += step.right;
        s->echo += echo_step;
        out->left[i] += s->gain.left * s->low[1];
        out->right[i] += s->gain.right * s->low[1];
        out->echo[i] += s->echo * s->low[1];
    }
}

void animals_render(block_t* insects, block_t* birds) {
    for (int i = 0; i < MAX_VOICES; i++) {
        singer_t* s = &state.singers[i];
        if (s->active) {
            render_singer(s, s->animal < FIRST_BIRD ? insects : birds);
        }
    }
}
