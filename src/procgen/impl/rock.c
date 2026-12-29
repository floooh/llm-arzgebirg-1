// LLM maintained
#include "procgen/rock.h"
#include "base/noise.h"

#define MAX_SIDE (48)               // triangles along one side of a body

//=== gneiss ===================================================================
vec3_t rock_layers(void) {
    return vm_normalize(vec3(0.35f, 1.0f, 0.25f));
}

// joints are nearly at right angles to the layers, but the walls don't lean over that much
static vec3_t joint(vec3_t dir) {
    const vec3_t n = rock_layers();
    return vm_normalize(mad3(dir, n, -0.6f * vm_dot(dir, n)));
}

void rock_init_gneiss(rock_gneiss_t* b, rng_t* rng) {
    b->seed = rng_int(rng, 100000);
    const vec3_t ju = joint(b->u), jv = joint(b->v);
    // loose blocks have turned
    const vec3_t up = b->n.y > 0.999f ? rock_layers() : b->n;
    for (int k = 0; k < ROCK_BLOCKS; k++) {
        for (int i = 0; i < ROCK_PLANES; i++) {
            rock_plane_t* p = &b->planes[k][i];
            if (i < 6) {
                const vec3_t axis = i < 2 ? ju : (i < 4 ? up : jv);
                const float size = i < 2 ? b->size.x : (i < 4 ? b->size.y : b->size.z);
                // the first block makes sure that the body has the full size
                const float part = k == 0 ? 0.95f : rng_range(rng, 0.45f, 1.0f);
                vec3_t n = vm_add(vm_mul(axis, (i & 1) ? -1.0f : 1.0f), rng_vec3(rng, 0.13f));
                if (i < 2 || i > 3) {
                    // narrower at the top, most of all the front
                    n.y += i == 0 ? 0.28f : 0.18f;
                }
                p->normal = vm_normalize(n);
                p->dist = size * (k == 0 && i != 2 ? 0.8f : part);
            } else {
                // cuts off a corner
                const vec3_t d = vm_normalize(rng_vec3(rng, 1.0f));
                const vec3_t e = vec3(
                    vm_dot(d, b->u) * b->size.x, vm_dot(d, b->n) * b->size.y, vm_dot(d, b->v) * b->size.z
                );
                p->normal = d;
                p->dist = vm_length(e) * rng_range(rng, 0.80f, 1.1f);
            }
        }
    }
}

// The rock is split into cells by its layers and joints, and some cells have weathered more than others. 'p' is the
// position relative to the center.
static float weathering(const rock_gneiss_t* b, vec3_t p, vec3_t size, int seed) {
    const vec3_t n = rock_layers();
    // the borders aren't straight, and the layers don't have the same thickness
    const float across = vm_dot(p, n) / size.y + 0.35f * noise2(p.x * 0.23f, p.z * 0.23f, 501);
    const int layer = (int)floorf(across + 0.45f * noise2(across * 0.7f, 0.5f, b->seed + seed));
    const float shift = hash_float(hash2(layer, b->seed + seed));
    const int iu = (int)floorf(vm_dot(p, b->u) / size.x + shift + 0.25f * noise2(p.y * 0.3f, p.z * 0.2f, 502));
    const int iv = (int)floorf(vm_dot(p, b->v) / size.z + 3.0f * shift + 0.25f * noise2(p.y * 0.3f, p.x * 0.2f, 503));
    return hash_float(hash3(layer, iu * 57 + iv, b->seed + seed));
}

// the surface in the direction 'd', 'depth' is 0 to 1 for the cracks
static vec3_t surface(const rock_gneiss_t* b, vec3_t d, bool detail, float* depth) {
    float far = 0.0f;
    for (int k = 0; k < ROCK_BLOCKS; k++) {
        float near = 1e6f;
        for (int i = 0; i < ROCK_PLANES; i++) {
            const rock_plane_t* p = &b->planes[k][i];
            const float c = vm_dot(d, p->normal);
            if (c > 1e-3f) {
                near = fminf(near, p->dist / c);
            }
        }
        far = fmaxf(far, near);
    }
    const vec3_t p = vm_mul(d, far);
    const float big = weathering(b, p, vec3(3.6f, 2.3f, 4.2f), 0);
    const float small = detail ? weathering(b, p, vec3(1.5f, 0.62f, 1.9f), 100) : 0.5f;
    // loose blocks are small
    const float scale = fminf(1.0f, 0.14f * vm_length(b->size));
    *depth = 0.65f * big * big + 0.35f * small;
    return vm_mul(d, far - scale * (1.5f * big * big + 0.55f * small));
}

static void add_triangle(
    mesh_t* m, const rock_gneiss_t* b, const mesh_ground_t* ground, const vec3_t p[3], const float depth[3]
) {
    const vec3_t cross = vm_cross(vm_sub(p[1], p[0]), vm_sub(p[2], p[0]));
    if (vm_length(cross) < 1e-6f) {
        return;
    }
    float above[3];
    vec3_t q[3];
    for (int i = 0; i < 3; i++) {
        q[i] = vm_add(b->center, p[i]);
        above[i] = q[i].y - ground->height(q[i].x, q[i].z, ground->arg);
    }
    if (fmaxf(above[0], fmaxf(above[1], above[2])) < -0.3f) {
        return;
    }
    const vec3_t normal = vm_normalize(cross);
    // less light below an overhang, and next to the ground
    const float under = 1.0f - 0.45f * sat(-normal.y * 1.5f);
    int idx[3];
    for (int i = 0; i < 3; i++) {
        idx[i] = mesh_vertex(m, &(mesh_vertex_t){
            .pos = q[i], .normal = normal, .uv = vec2(above[i], 0.0f),
            .ao = under * mix(0.5f, 1.0f, smooth(-0.3f, 2.0f, above[i])) * (1.0f - 0.45f * depth[i]),
        });
    }
    mesh_triangle(m, idx[0], idx[1], idx[2]);
}

// one side of a box, which is then moved to the surface
static void add_side(
    mesh_t* m, const rock_gneiss_t* b, const mesh_ground_t* ground, vec3_t n, vec3_t s, vec3_t t, rock_detail_t detail
) {
    static const float sizes[NUM_ROCK_DETAILS] = {
        [ROCK_DETAIL_FULL] = 0.42f, [ROCK_DETAIL_MEDIUM] = 1.0f, [ROCK_DETAIL_LOW] = 2.4f,
    };
    const float size = sizes[detail];
    const vec3_t half = b->size;
    const int ns = clampi((int)ceilf(2.0f * fabsf(vm_dot(s, half)) / size), 2, MAX_SIDE);
    const int nt = clampi((int)ceilf(2.0f * fabsf(vm_dot(t, half)) / size), 2, MAX_SIDE);
    static vec3_t points[(MAX_SIDE + 1) * (MAX_SIDE + 1)];
    static float depth[(MAX_SIDE + 1) * (MAX_SIDE + 1)];
    for (int j = 0; j <= nt; j++) {
        for (int i = 0; i <= ns; i++) {
            const float a = 2.0f * (float)i / (float)ns - 1.0f, c = 2.0f * (float)j / (float)nt - 1.0f;
            const vec3_t q = vm_mul(mad3(mad3(n, s, a), t, c), half);
            const vec3_t d = mad3(mad3(vm_mul(b->u, q.x), b->n, q.y), b->v, q.z);
            const int k = j * (ns + 1) + i;
            points[k] = surface(b, vm_normalize(d), detail != ROCK_DETAIL_LOW, &depth[k]);
        }
    }
    for (int j = 0; j < nt; j++) {
        for (int i = 0; i < ns; i++) {
            const int k = j * (ns + 1) + i, k2 = k + ns + 1;
            // the diagonals change their direction, otherwise they look like a pattern
            const bool flip = hash2(k, b->seed) & 1;
            const int idx[6] = { k, k + 1, flip ? k2 : k2 + 1, flip ? k + 1 : k, k2 + 1, k2 };
            for (int e = 0; e < 6; e += 3) {
                const int x = idx[e], y = idx[e + 1], z = idx[e + 2];
                add_triangle(
                    m, b, ground, (vec3_t[3]){ points[x], points[y], points[z] },
                    (float[3]){ depth[x], depth[y], depth[z] }
                );
            }
        }
    }
}

void rock_gneiss_mesh(mesh_t* m, const rock_gneiss_t* b, mesh_ground_t ground, rock_detail_t detail) {
    const vec3_t x = vec3(1, 0, 0), y = vec3(0, 1, 0), z = vec3(0, 0, 1);
    // (u, n, v) is left-handed for some of them
    const bool left = vm_dot(vm_cross(b->u, b->n), b->v) < 0.0f;
    const vec3_t axis[3][3] = { { x, y, z }, { y, z, x }, { z, x, y } };
    for (int k = 0; k < 6; k++) {
        const vec3_t* a = axis[k / 2];
        const vec3_t n = vm_mul(a[0], (k & 1) ? -1.0f : 1.0f);
        const bool swap = ((k & 1) != 0) != left;
        add_side(m, b, &ground, n, swap ? a[2] : a[1], swap ? a[1] : a[2], detail);
    }
}

//=== basalt ===================================================================
void rock_init_basalt(rock_basalt_t* c) {
    const int num = c->num_sides;
    vec3_t sum = vec3(0.0f, 0.0f, 0.0f);
    for (int i = 0; i < num; i++) {
        sum = vm_add(sum, vm_add(c->top[i], c->bottom[i]));
    }
    c->center = vm_mul(sum, 0.5f / (float)num);
    c->radius = 0.0f;
    for (int i = 0; i < num; i++) {
        c->radius = fmaxf(c->radius, vm_distance(c->center, c->top[i]));
        c->radius = fmaxf(c->radius, vm_distance(c->center, c->bottom[i]));
        const vec3_t along = vm_sub(c->bottom[(i + 1) % num], c->bottom[i]);
        const vec3_t n = vm_normalize(vm_cross(along, vm_sub(c->top[i], c->bottom[i])));
        c->planes[i] = (rock_plane_t){ .normal = n, .dist = vm_dot(vm_sub(c->bottom[i], c->center), n) };
    }
    const vec3_t* rings[2] = { c->top, c->bottom };
    for (int k = 0; k < 2; k++) {
        const vec3_t* r = rings[k];
        const vec3_t a = vm_sub(r[num / 3], r[0]), b = vm_sub(r[2 * num / 3], r[0]);
        const vec3_t n = vm_mul(vm_normalize(vm_cross(a, b)), k == 0 ? 1.0f : -1.0f);
        c->planes[num + k] = (rock_plane_t){ .normal = n, .dist = vm_dot(vm_sub(r[0], c->center), n) };
    }
    for (int i = num + 2; i < ROCK_PLANES; i++) {
        c->planes[i] = c->planes[num];
    }
}

rock_basalt_t rock_broken_basalt(vec3_t pos, float size, uint32_t seed) {
    rng_t rng = rng_init(seed);
    rock_basalt_t res = {
        .num_sides = rng_range(&rng, 0.0f, 1.0f) < 0.7f ? 6 : 5, .shade = rng_range(&rng, 0.1f, 0.7f),
    };
    // most of them lie on the slope, some lean against others
    const float yaw = rng_range(&rng, 0.0f, 2.0f * VECMATH_PI), lift = rng_range(&rng, -0.35f, 0.35f);
    const vec3_t axis = vm_normalize(vec3(cosf(yaw), lift, sinf(yaw)));
    const vec3_t u = vm_normalize(vm_cross(axis, vec3(0.0f, 1.0f, 0.0f))), v = vm_cross(u, axis);
    const float r = rng_range(&rng, 0.42f, 0.70f) * fminf(size, 1.2f), len = 0.9f * size;
    const vec3_t center = vec3(pos.x, pos.y + 0.3f * r, pos.z);
    for (int i = 0; i < res.num_sides; i++) {
        const float a = step_angle(i, res.num_sides) + rng_range(&rng, -0.18f, 0.18f);
        const vec3_t q = mad3(mad3(center, u, r * cosf(a)), v, -r * sinf(a));
        res.top[i] = mad3(q, axis, len + 0.35f * r * sinf(a));
        res.bottom[i] = mad3(q, axis, -len);
        res.open[i] = 1.0f;
    }
    rock_init_basalt(&res);
    return res;
}

// The texture coordinate tells the shader that this is basalt, and how bright it is.
static int column_vertex(
    mesh_t* m, const rock_basalt_t* c, const mesh_ground_t* ground, vec3_t pos, vec3_t normal, float ao
) {
    const float above = pos.y - ground->height(pos.x, pos.z, ground->arg);
    return mesh_vertex(m, &(mesh_vertex_t){
        .pos = pos, .normal = normal, .uv = vec2(above, c->shade),
        .ao = ao * mix(0.55f, 1.0f, smooth(-0.3f, 2.5f, above)),
    });
}

void rock_basalt_mesh(mesh_t* m, const rock_basalt_t* c, mesh_ground_t ground, rock_detail_t detail) {
    const int num = c->num_sides;
    for (int i = 0; i < num; i++) {
        const int k = (i + 1) % num;
        if (c->hidden[i] > 0.98f) {
            continue;
        }
        const vec3_t n = c->planes[i].normal;
        const vec3_t a = vm_lerp(c->bottom[i], c->top[i], c->hidden[i]);
        const vec3_t b = vm_lerp(c->bottom[k], c->top[k], c->hidden[i]);
        const float ao_a = mix(0.35f, 1.0f, c->open[i]), ao_b = mix(0.35f, 1.0f, c->open[k]);
        // the light changes along the column
        const int steps = detail == ROCK_DETAIL_FULL ? 1 + (int)(vm_distance(a, c->top[i]) / 2.5f) : 1;
        int prev_a = 0, prev_b = 0;
        for (int s = 0; s <= steps; s++) {
            const float t = (float)s / (float)steps;
            const int va = column_vertex(m, c, &ground, vm_lerp(a, c->top[i], t), n, ao_a);
            const int vb = column_vertex(m, c, &ground, vm_lerp(b, c->top[k], t), n, ao_b);
            if (s > 0) {
                mesh_triangle(m, prev_a, prev_b, vb);
                mesh_triangle(m, prev_a, vb, va);
            }
            prev_a = va;
            prev_b = vb;
        }
    }
    // the ends
    for (int end = 0; end < 2; end++) {
        const vec3_t n = c->planes[num + end].normal;
        const vec3_t* ring = end == 0 ? c->top : c->bottom;
        if (n.y < -0.9f) {
            continue;
        }
        int idx[ROCK_SIDES];
        for (int i = 0; i < num; i++) {
            idx[i] = column_vertex(m, c, &ground, ring[end == 0 ? i : num - 1 - i], n, 1.0f);
        }
        for (int i = 2; i < num; i++) {
            mesh_triangle(m, idx[0], idx[i - 1], idx[i]);
        }
    }
}
