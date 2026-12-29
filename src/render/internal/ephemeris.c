// LLM maintained
// The formulas are from Paul Schlyter, https://stjarnhimlen.se/comp/ppcomp.html. In 1450, the error is about 0.1
// degrees.
#include "render/internal/ephemeris.h"

#define LATITUDE (50.53)
#define LONGITUDE (12.78)
// 28 August 1450, midnight UT. In days, 1.0 is 1 January 2000 at midnight. The same as DAY in tools/sky.py, which
// starts 1.5 days later.
#define FIRST_DAY (2250909.5 - 2451543.5)
#define MOON_DISTANCE (60.3f)       // in radii of the earth

// in degrees
static double sin_deg(double a) {
    return sin(a * (3.14159265358979 / 180.0));
}

static double cos_deg(double a) {
    return cos(a * (3.14159265358979 / 180.0));
}

static double atan2_deg(double y, double x) {
    return atan2(y, x) * (180.0 / 3.14159265358979);
}

// angle from the point of the orbit which is closest to the center, 'm' would be the angle in a circle
static double orbit_angle(double e, double m) {
    double x = m;
    for (int i = 0; i < 6; i++) {
        x = m + e * (180.0 / 3.14159265358979) * sin_deg(x);
    }
    return atan2_deg(sqrt(1.0 - e * e) * sin_deg(x), cos_deg(x) - e);
}

// from longitude and latitude on the ecliptic to the equator, x: right ascension 0, y: 90 degrees, z: the pole
static vec3_t to_equator(double lon, double lat, double tilt) {
    const double x = cos_deg(lon) * cos_deg(lat), y = sin_deg(lon) * cos_deg(lat), z = sin_deg(lat);
    return vec3(
        (float)x, (float)(y * cos_deg(tilt) - z * sin_deg(tilt)), (float)(y * sin_deg(tilt) + z * cos_deg(tilt))
    );
}

static vec3_t moon_position(double d, double sun_lon, double sun_m, double tilt) {
    const double node = 125.1228 - 0.0529538083 * d, incl = 5.1454;
    const double w = 318.0634 + 0.1643573223 * d, m = 115.3654 + 13.0649929509 * d;
    const double u = orbit_angle(0.0549, m) + w;
    const double x = cos_deg(node) * cos_deg(u) - sin_deg(node) * sin_deg(u) * cos_deg(incl);
    const double y = sin_deg(node) * cos_deg(u) + cos_deg(node) * sin_deg(u) * cos_deg(incl);
    double lon = atan2_deg(y, x), lat = asin(sin_deg(u) * sin_deg(incl)) * (180.0 / 3.14159265358979);
    // the sun pulls the moon out of its orbit, D is the distance to the sun, and F to the node
    const double D = node + w + m - sun_lon, F = w + m;
    lon += -1.274 * sin_deg(m - 2.0 * D) + 0.658 * sin_deg(2.0 * D) - 0.186 * sin_deg(sun_m)
        - 0.059 * sin_deg(2.0 * m - 2.0 * D) - 0.057 * sin_deg(m - 2.0 * D + sun_m) + 0.053 * sin_deg(m + 2.0 * D)
        + 0.046 * sin_deg(2.0 * D - sun_m) + 0.041 * sin_deg(m - sun_m) - 0.035 * sin_deg(D)
        - 0.031 * sin_deg(m + sun_m);
    lat += -0.173 * sin_deg(F - 2.0 * D) - 0.055 * sin_deg(m - F - 2.0 * D) - 0.046 * sin_deg(m + F - 2.0 * D)
        + 0.033 * sin_deg(F + 2.0 * D) + 0.017 * sin_deg(2.0 * m + F);
    return to_equator(lon, lat, tilt);
}

ephemeris_t ephemeris_get(int day, float hour) {
    const double d = FIRST_DAY + (double)day + ((double)hour - LONGITUDE / 15.0) / 24.0;
    const double tilt = 23.4393 - 3.563e-7 * d;
    const double sun_m = 356.0470 + 0.9856002585 * d, sun_w = 282.9404 + 4.70935e-5 * d;
    const vec3_t sun = to_equator(sun_w + orbit_angle(0.016709 - 1.151e-9 * d, sun_m), 0.0, tilt);
    const vec3_t moon = moon_position(d, sun_w + sun_m, sun_m, tilt);
    // The time of a sundial already tells how far the sky has turned: this right ascension is in the south.
    const double south = atan2_deg((double)sun.y, (double)sun.x) + ((double)hour - 12.0) * 15.0;
    const float c = (float)cos_deg(south), s = (float)sin_deg(south);
    const float cos_lat = (float)cos_deg(LATITUDE), sin_lat = (float)sin_deg(LATITUDE);
    const vec3_t x = vec3(-s, cos_lat * c, sin_lat * c);
    const vec3_t y = vec3(c, cos_lat * s, sin_lat * s);
    const vec3_t z = vec3(0.0f, sin_lat, -cos_lat);
    const mat33_t to_world = { .x = x, .y = y, .z = z };
    ephemeris_t res = {
        .sun = vm_mul(sun, to_world),
        .moon_lit = 0.5f - 0.5f * vm_dot(sun, moon),
        .equator = { x, y, z },
    };
    // The moon is close: seen from here, it's lower than from the center of the earth.
    vec3_t dir = vm_mul(moon, to_world);
    dir.y -= 1.0f / MOON_DISTANCE;
    res.moon = vm_normalize(dir);
    // its axis is nearly at a right angle to the ecliptic
    const vec3_t pole = vm_mul(to_equator(0.0, 90.0, tilt), to_world);
    res.moon_north = vm_normalize(mad3(pole, res.moon, -vm_dot(pole, res.moon)));
    return res;
}
