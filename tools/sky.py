#!/usr/bin/env python3
# LLM maintained
"""Creates data/stars.bin, the stars and planets of the year 1450. It's embedded into the program.

    python3 tools/sky.py download data/sky      (0.6 MB, only once)
    python3 tools/sky.py convert data/sky data

Stars: Bright Star Catalogue, 5th revised edition (Hoffleit and Warren, 1991). Each star moves back to its position in
1450, and then the coordinate system does the same: the axis of the earth had another direction. In 1450, the pole star
was 3.5 degrees away from the pole.
Planets: orbital elements by Paul Schlyter, https://stjarnhimlen.se/comp/ppcomp.html. They are for the first night
(DAY), later the error is up to one degree per day.

File format, see src/render/internal/stars.c: uint16[4] for each star with right ascension, declination, magnitude and
color (B-V, planets have COLOR_PLANET more).
"""
import gzip
import math
import os
import struct
import sys
import urllib.request

FILES = {
    "bsc5.dat.gz": "http://tdc-www.harvard.edu/catalogs/bsc5.dat.gz",
}
# 28 August 1450 in the Julian calendar at midnight UT, days since 1 January 2000 12:00. The same as in ephemeris.c.
DAY = 2250909.5 - 2451545.0
FAINTEST = 6.5
# stars further south never rise in Saxony
SOUTH = -40.0
MAGNITUDE = (-5.0, 7.0)
COLOR = (-0.5, 4.5)
COLOR_PLANET = 2.5
# T Coronae Borealis: the catalog has the brightness of its outburst
IGNORE = {5958}


def direction(lon, lat):
    lon, lat = math.radians(lon), math.radians(lat)
    return [math.cos(lat) * math.cos(lon), math.cos(lat) * math.sin(lon), math.sin(lat)]


def angles(v):
    return math.degrees(math.atan2(v[1], v[0])) % 360.0, math.degrees(math.atan2(v[2], math.hypot(v[0], v[1])))


def transform(m, v):
    return [sum(m[i][k] * v[k] for k in range(3)) for i in range(3)]


def precession(t):
    """From the equator of J2000 to the one of another date, t: centuries since 2000 (Lieske 1977)."""
    zeta = math.radians((2306.2181 * t + 0.30188 * t**2 + 0.017998 * t**3) / 3600.0)
    z = math.radians((2306.2181 * t + 1.09468 * t**2 + 0.018203 * t**3) / 3600.0)
    theta = math.radians((2004.3109 * t - 0.42665 * t**2 - 0.041833 * t**3) / 3600.0)
    cx, sx, cz, sz = math.cos(zeta), math.sin(zeta), math.cos(z), math.sin(z)
    ct, st = math.cos(theta), math.sin(theta)
    return [
        [cx * ct * cz - sx * sz, -sx * ct * cz - cx * sz, -st * cz],
        [cx * ct * sz + sx * cz, -sx * ct * sz + cx * cz, -st * sz],
        [cx * st, -sx * st, ct],
    ]


# from the equator of J2000 to galactic coordinates (Hipparcos catalogue, volume 1, 1.5.3)
GALACTIC = [
    [-0.0548755604, -0.8734370902, -0.4838350155],
    [+0.4941094279, -0.4448296300, +0.7469822445],
    [-0.8676661490, -0.1980763734, +0.4559837762],
]


def read_stars(path):
    """Yields number, position in 1450 on the equator of 1450, magnitude, color."""
    years = DAY / 365.25
    matrix = precession(years / 100.0)
    for line in gzip.open(path, "rt", encoding="latin-1"):
        if not line[75:77].strip() or not line[102:107].strip():
            continue
        ra = 15.0 * (int(line[75:77]) + int(line[77:79]) / 60.0 + float(line[79:83]) / 3600.0)
        dec = int(line[84:86]) + int(line[86:88]) / 60.0 + int(line[88:90]) / 3600.0
        dec = -dec if line[83] == "-" else dec
        # seconds of arc per year on the sky
        p = direction(ra, dec)
        east, north = direction(ra + 90.0, 0.0), direction(ra, dec + 90.0)
        k = math.radians(years / 3600.0)
        move_ra, move_dec = float(line[148:154].strip() or 0) * k, float(line[154:160].strip() or 0) * k
        p = [p[i] + east[i] * move_ra + north[i] * move_dec for i in range(3)]
        yield int(line[0:4]), angles(transform(matrix, p)), float(line[102:107]), float(line[109:114].strip() or 0)


# N, i, w, a, e, M, each with its change per day, then the magnitude at a distance of 1, and its change with the phase
PLANETS = {
    "Mercury": (48.3313, 3.24587e-5, 7.0047, 5.00e-8, 29.1241, 1.01444e-5, 0.387098, 0.205635, 5.59e-10,
                168.6562, 4.0923344368, -0.36, 0.027, 0.9),
    "Venus": (76.6799, 2.46590e-5, 3.3946, 2.75e-8, 54.8910, 1.38374e-5, 0.723330, 0.006773, -1.302e-9,
              48.0052, 1.6021302244, -4.34, 0.013, 0.8),
    "Mars": (49.5574, 2.11081e-5, 1.8497, -1.78e-8, 286.5016, 2.92961e-5, 1.523688, 0.093405, 2.516e-9,
             18.6021, 0.5240207766, -1.51, 0.016, 1.4),
    "Jupiter": (100.4542, 2.76854e-5, 1.3030, -1.557e-7, 273.8777, 1.64505e-5, 5.20256, 0.048498, 4.469e-9,
                19.8950, 0.0830853001, -9.40, 0.014, 0.8),
    "Saturn": (113.6634, 2.38980e-5, 2.4886, -1.081e-7, 339.3939, 2.97661e-5, 9.55475, 0.055546, -9.499e-9,
               316.9670, 0.0334442282, -8.88, 0.044, 0.9),
}


def orbit(a, e, m):
    """Position in the plane of the orbit: distance and angle from the perihelion."""
    m = math.radians(m % 360.0)
    x = m
    for _ in range(20):
        x -= (x - e * math.sin(x) - m) / (1.0 - e * math.cos(x))
    px, py = a * (math.cos(x) - e), a * math.sqrt(1.0 - e * e) * math.sin(x)
    return math.hypot(px, py), math.degrees(math.atan2(py, px))


def planet_positions(day):
    """Yields name, position on the equator of the date, magnitude, color. 'day' as DAY."""
    d = day + 1.5
    r, v = orbit(1.0, 0.016709 - 1.151e-9 * d, 356.0470 + 0.9856002585 * d)
    sun = [r * x for x in direction(v + 282.9404 + 4.70935e-5 * d, 0.0)]
    tilt = math.radians(23.4393 - 3.563e-7 * d)
    mj = math.radians(PLANETS["Jupiter"][9] + PLANETS["Jupiter"][10] * d)
    ms = math.radians(PLANETS["Saturn"][9] + PLANETS["Saturn"][10] * d)

    def wave(jupiter, saturn, phase):
        return math.sin(jupiter * mj - saturn * ms + math.radians(phase))

    # how these two change the orbit of each other
    change = {
        "Jupiter": -0.332 * wave(2, 5, -67.6) - 0.056 * wave(2, 2, 21) + 0.042 * wave(3, 5, 21) - 0.036 * wave(1, 2, 0)
        + 0.022 * math.cos(mj - ms) + 0.023 * wave(2, 3, 52) - 0.016 * wave(1, 5, -69),
        "Saturn": 0.812 * wave(2, 5, -67.6) - 0.229 * math.cos(2 * mj - 4 * ms - math.radians(2))
        + 0.119 * wave(1, 2, -3) + 0.046 * wave(2, 6, -69) + 0.014 * wave(1, 3, 32),
    }
    for name, (n0, n1, i0, i1, w0, w1, a, e0, e1, m0, m1, bright, phase, color) in PLANETS.items():
        r, v = orbit(a, e0 + e1 * d, m0 + m1 * d)
        node, tilt_orbit, u = math.radians(n0 + n1 * d), math.radians(i0 + i1 * d), math.radians(v + w0 + w1 * d)
        p = [
            math.cos(node) * math.cos(u) - math.sin(node) * math.sin(u) * math.cos(tilt_orbit),
            math.sin(node) * math.cos(u) + math.cos(node) * math.sin(u) * math.cos(tilt_orbit),
            math.sin(u) * math.sin(tilt_orbit),
        ]
        lon, lat = angles(p)
        p = [r * x for x in direction(lon + change.get(name, 0.0), lat)]
        p = [p[i] + sun[i] for i in range(3)]
        dist, sun_dist = math.hypot(*p), math.hypot(*sun)
        angle = math.degrees(math.acos((r * r + dist * dist - sun_dist**2) / (2.0 * r * dist)))
        mag = bright + 5.0 * math.log10(r * dist) + phase * angle
        if name == "Saturn":
            # the rings are brighter when they are open
            lon, lat = (math.radians(x) for x in angles(p))
            ring_tilt, ring_node = math.radians(28.06), math.radians(169.51 + 3.82e-5 * d)
            ring = math.sin(lat) * math.cos(ring_tilt)
            ring -= math.cos(lat) * math.sin(ring_tilt) * math.sin(lon - ring_node)
            mag += -2.6 * abs(ring) + 1.25 * ring**2
        eq = [p[0], p[1] * math.cos(tilt) - p[2] * math.sin(tilt), p[1] * math.sin(tilt) + p[2] * math.cos(tilt)]
        yield name, angles(eq), mag, color + COLOR_PLANET


def pack(value, limits):
    return round(max(0.0, min(1.0, (value - limits[0]) / (limits[1] - limits[0]))) * 65535.0)


def convert_stars(source, target):
    stars = [s for s in read_stars(source) if s[2] <= FAINTEST and s[1][1] > SOUTH and s[0] not in IGNORE]
    planets = list(planet_positions(DAY + 0.9))
    for name, (ra, dec), mag, _ in planets:
        print(f"{name}: right ascension {ra / 15.0:.2f} h, declination {dec:.1f}, magnitude {mag:.1f}")
    # the brightest first, so that it's possible to draw only some of them
    stars = sorted(stars + planets, key=lambda s: s[2])
    with open(target, "wb") as f:
        for _, (ra, dec), mag, color in stars:
            position = pack(ra, (0, 360)), pack(dec, (-90, 90))
            f.write(struct.pack("<4H", *position, pack(mag, MAGNITUDE), pack(color, COLOR)))
    print(f"{len(stars)} stars")
    # the Milky Way has no data, it only needs to know where it is
    matrix = precession(DAY / 36525.0)
    print("from the equator of 1450 to galactic coordinates, for stars.c:")
    for row in GALACTIC:
        print("    { " + ", ".join(f"{sum(row[k] * matrix[i][k] for k in range(3)):.7f}f" for i in range(3)) + " },")


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "download":
        os.makedirs(sys.argv[2], exist_ok=True)
        for name, url in FILES.items():
            path = os.path.join(sys.argv[2], name)
            if not os.path.exists(path):
                urllib.request.urlretrieve(url, path)
    elif len(sys.argv) == 4 and sys.argv[1] == "convert":
        convert_stars(os.path.join(sys.argv[2], "bsc5.dat.gz"), os.path.join(sys.argv[3], "stars.bin"))
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
