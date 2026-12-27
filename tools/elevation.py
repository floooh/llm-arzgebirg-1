#!/usr/bin/env python3
# LLM maintained
"""Converts elevation data into data/height.bin (the map) and data/outer.bin (the surroundings), which are embedded into
the program.

    python3 -m venv venv && venv/bin/pip install numpy tifffile imagecodecs
    venv/bin/python tools/elevation.py download data/dgm1       (about 1 GB, only once)
    venv/bin/python tools/elevation.py convert data/dgm1 data/height.bin
    venv/bin/python tools/elevation.py download-outer data/glo90    (7 MB)
    venv/bin/python tools/elevation.py convert-outer data/glo90 data/outer.bin

Source of the map: https://www.geodaten.sachsen.de/ (GeoSN, dl-de/by-2-0), DGM1 tiles of 2x2 km, ETRS89 / UTM zone 33.
Source of the surroundings, also in Bohemia: Copernicus DEM GLO-90, https://doi.org/10.5270/ESA-c5d3d65, tiles of one
degree in geographic coordinates. It's a surface model, so forests are a few meters too high.

File format, all values are little endian. The decoder is src/world/heightmap.c, both must be changed together:

    char[4] magic 'HGT1', uint16 size, uint16 unit (steps per meter), float32 lowest elevation in meters,
    uint8 first step, uint8 number of levels, uint8 quantizer[levels] (in units), then the range coder data

The grid is refined from coarse to fine. Each new sample is predicted from the samples which are already
known, and only the quantized difference is stored. So the error is at most half of the quantizer.
"""
import concurrent.futures
import io
import os
import struct
import sys
import urllib.request
import zipfile

URL = "https://geocloud.landesvermessung.sachsen.de/public.php/dav/files/JCcXyifaNdLDnxZ/{}"
TILE_KM = 2
TILES_E = range(338, 354, TILE_KM)
TILES_N = range(5592, 5608, TILE_KM)
# the part which is used, in meters
WINDOW_E, WINDOW_N, WINDOW_SIZE = 339000, 5593000, 14000

SIZE = 1024
UNIT = 8                # steps per meter
FIRST_STEP = 64
QUANT = [2, 2, 2, 3, 4, 5, 6]     # for the steps 64, 32, 16, 8, 4, 2, 1

# The surroundings have the same center, but are 5 times as wide: 20 km in each direction in the game, 28 km in reality.
OUTER_URL = "https://copernicus-dem-90m.s3.amazonaws.com/{0}/{0}.tif"
OUTER_TILES = ["Copernicus_DSM_COG_30_N50_00_E012_00_DEM", "Copernicus_DSM_COG_30_N50_00_E013_00_DEM"]
OUTER_WINDOW = 5 * WINDOW_SIZE
OUTER_SIZE = 512
OUTER_UNIT = 2
OUTER_QUANT = [2, 2, 2, 3, 4, 6, 7]
NUM_CTX = 8


def tile_name(e, n):
    return f"dgm1_33{e}_{n}_2_sn_tiff.zip"


def download(out_dir):
    os.makedirs(out_dir, exist_ok=True)

    def fetch(name):
        path = os.path.join(out_dir, name)
        if not os.path.exists(path):
            with urllib.request.urlopen(URL.format(name), timeout=200) as f:
                data = f.read()
            with open(path + ".part", "wb") as f:
                f.write(data)
            os.rename(path + ".part", path)
        return name

    names = [tile_name(e, n) for e in TILES_E for n in TILES_N]
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        for name in pool.map(fetch, names):
            print(name)


def load(in_dir):
    """The whole area with 1 m resolution, the first row is in the north."""
    import numpy as np
    import tifffile
    px = TILE_KM * 1000
    res = np.zeros((len(TILES_N) * px, len(TILES_E) * px), np.float32)

    def load_tile(pos):
        e, n = pos
        with zipfile.ZipFile(os.path.join(in_dir, tile_name(e, n))) as z:
            tif = next(i for i in z.namelist() if i.endswith(".tif"))
            img = tifffile.imread(io.BytesIO(z.read(tif)))
        assert img.shape == (px, px), (e, n, img.shape)
        x = (e - TILES_E[0]) * 1000
        y = (TILES_N[-1] - n) * 1000
        res[y:y + px, x:x + px] = img

    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        list(pool.map(load_tile, [(e, n) for e in TILES_E for n in TILES_N]))
    assert res.min() > 100 and res.max() < 1300, (res.min(), res.max())
    return res


def resample(src):
    """Average over the area of each sample, with a tent filter which is two samples wide."""
    import numpy as np
    step = WINDOW_SIZE / SIZE
    x0 = WINDOW_E - TILES_E[0] * 1000
    y0 = (TILES_N[-1] + TILE_KM) * 1000 - (WINDOW_N + WINDOW_SIZE)

    def weights(start, num_src):
        w = np.zeros((SIZE, num_src), np.float32)
        for i in range(SIZE):
            c = start + (i + 0.5) * step - 0.5
            j = np.arange(max(0, int(c - step)), min(num_src, int(c + step) + 2))
            k = np.maximum(0, 1 - np.abs(j - c) / step)
            w[i, j] = k / k.sum()
        return w

    return weights(y0, src.shape[0]) @ src @ weights(x0, src.shape[1]).T


def remove_modern_structures(height):
    """Removes the pumped-storage plant in Markersbach: two basins and a dam from the 1970s.

    The masked areas are filled in from their border. In the lower basin, the bottom of the old valley is
    restored between the foot of the dam and the place where the stream enters. All positions are in samples."""
    import numpy as np
    n = SIZE
    y, x = np.mgrid[0:n, 0:n].astype(np.float64)

    def capsule(x0, y0, x1, y1, radius):
        t = np.clip(((x - x0) * (x1 - x0) + (y - y0) * (y1 - y0)) / ((x1 - x0) ** 2 + (y1 - y0) ** 2), 0, 1)
        return np.hypot(x - x0 - t * (x1 - x0), y - y0 - t * (y1 - y0)) < radius

    upper = capsule(735, 705, 719, 733, 29)
    lower = (np.abs(height - 558) < 4) & (x > 755) & (x < 870) & (y > 555) & (y < 680)
    lower |= capsule(765, 572, 785, 560, 9)
    for _ in range(3):
        lower[1:-1, 1:-1] |= lower[:-2, 1:-1] | lower[2:, 1:-1] | lower[1:-1, :-2] | lower[1:-1, 2:]
    mask = upper | lower
    res = height.astype(np.float64)
    valley = [(766, 546), (776, 562), (783, 580), (796, 598), (812, 612), (830, 625), (845, 638), (860, 655), (862, 682)]
    steps = [np.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(valley, valley[1:])]
    top, bottom = 560.0, float(height[546, 766])
    pos, fixed = 0.0, []
    for (a, b), length in zip(zip(valley, valley[1:]), steps):
        for i in range(int(length)):
            t = i / length
            h = bottom + (top - bottom) * (pos + i) / sum(steps)
            fixed.append((round(a[1] + (b[1] - a[1]) * t), round(a[0] + (b[0] - a[0]) * t), h))
        pos += length
    for fy, fx, h in fixed:
        res[fy, fx] = min(res[fy, fx], h)
        mask[fy, fx] = False
    for _ in range(4000):
        avg = 0.25 * (res[:-2, 1:-1] + res[2:, 1:-1] + res[1:-1, :-2] + res[1:-1, 2:])
        res[1:-1, 1:-1] = np.where(mask[1:-1, 1:-1], avg, res[1:-1, 1:-1])
    return res


class Encoder:
    """Binary range coder with adaptive probabilities, the same as in LZMA."""
    def __init__(self):
        self.low, self.range, self.cache, self.cache_size, self.out = 0, 0xFFFFFFFF, 0, 1, bytearray()

    def shift_low(self):
        if self.low < 0xFF000000 or self.low > 0xFFFFFFFF:
            carry = self.low >> 32
            self.out.append((self.cache + carry) & 0xFF)
            for _ in range(self.cache_size - 1):
                self.out.append((0xFF + carry) & 0xFF)
            self.cache_size = 0
            self.cache = (self.low >> 24) & 0xFF
        self.cache_size += 1
        self.low = (self.low << 8) & 0xFFFFFFFF

    def bit(self, probs, i, bit):
        bound = (self.range >> 12) * probs[i]
        if bit:
            self.low += bound
            self.range -= bound
            probs[i] -= probs[i] >> 5
        else:
            self.range = bound
            probs[i] += (4096 - probs[i]) >> 5
        while self.range < (1 << 24):
            self.range = (self.range << 8) & 0xFFFFFFFF
            self.shift_low()

    def finish(self):
        for _ in range(5):
            self.shift_low()
        return bytes(self.out)


def encode(height, quant):
    """'height' in units, as integers. Returns the data, and what the decoder will see."""
    n = len(height)
    src = height.tolist()
    rec = [[0] * n for _ in range(n)]
    mag = [[0] * n for _ in range(n)]
    enc = Encoder()

    def value(probs, ctx, v):
        # zero flag, sign, then unary with escape to Exp-Golomb
        a = abs(v)
        enc.bit(probs["zero"], ctx, a != 0)
        if a == 0:
            return
        enc.bit(probs["sign"], 0, v < 0)
        for i in range(12):
            enc.bit(probs["unary"], ctx * 12 + i, a > i + 1)
            if a <= i + 1:
                return
        a -= 13
        bits = (a + 1).bit_length() - 1
        for i in range(bits):
            enc.bit(probs["exp"], i, 1)
        enc.bit(probs["exp"], bits, 0)
        for i in range(bits - 1, -1, -1):
            enc.bit(probs["raw"], i, ((a + 1) >> i) & 1)

    def sample(probs, x, y, s, pred, q):
        d = src[y][x] - pred
        r = (abs(d) + q // 2) // q * (1 if d >= 0 else -1)
        near = 0
        if x >= s:
            near += mag[y][x - s]
        if y >= s:
            near += mag[y - s][x]
        if x >= s and y >= s:
            near += mag[y - s][x - s]
        if x + s < n and y >= s:
            near += mag[y - s][x + s]
        ctx = near if near < 4 else (4 if near < 7 else (5 if near < 12 else (6 if near < 24 else 7)))
        value(probs, ctx, r)
        rec[y][x] = pred + r * q
        mag[y][x] = abs(r)

    def cubic(a, b, c, d):
        return (9 * (b + c) - a - d + 8) >> 4

    def line(x, y, dx, dy):
        """Prediction at (x,y) from the known samples at -3, -1, +1, +3 steps, None if outside."""
        def get(i):
            px, py = x + i * dx, y + i * dy
            return rec[py][px] if 0 <= px < n and 0 <= py < n else None
        a, b, c, d = get(-3), get(-1), get(1), get(3)
        if b is None and c is None:
            return None
        if b is None:
            return c
        if c is None:
            return b
        return (b + c + 1) >> 1 if a is None or d is None else cubic(a, b, c, d)

    def join(a, b):
        if a is None:
            return b
        return a if b is None else (a + b + 1) >> 1

    def new_probs():
        return {"zero": [2048] * NUM_CTX, "sign": [2048], "unary": [2048] * (NUM_CTX * 12),
                "exp": [2048] * 20, "raw": [2048] * 20}

    probs = new_probs()
    s = FIRST_STEP
    for y in range(0, n, s):
        for x in range(0, n, s):
            pred = rec[y][x - s] if x > 0 else (rec[y - s][x] if y > 0 else 0)
            sample(probs, x, y, s, pred, quant[0])
    level = 1
    while s > 1:
        h, q = s // 2, quant[level]
        probs = new_probs()
        for y in range(h, n, s):
            for x in range(h, n, s):
                sample(probs, x, y, s, join(line(x, y, h, h), line(x, y, h, -h)), q)
        probs = new_probs()
        for y in range(0, n, h):
            for x in range(h if (y // h) % 2 == 0 else 0, n, s):
                sample(probs, x, y, h, join(line(x, y, h, 0), line(x, y, 0, h)), q)
        s, level = h, level + 1
    return enc.finish(), rec


def write(height, unit, quant, out_path):
    import numpy as np
    lowest = float(np.floor(height.min()))
    data, rec = encode(np.round((height - lowest) * unit).astype(int), quant)
    err = np.array(rec) / unit + lowest - height
    header = struct.pack("<4sHHfBB", b"HGT1", len(height), unit, lowest, FIRST_STEP, len(quant)) + bytes(quant)
    with open(out_path, "wb") as f:
        f.write(header + data)
    print(f"elevation: {height.min():.1f} .. {height.max():.1f} m")
    print(f"error: {np.sqrt((err ** 2).mean()):.2f} m RMS, {np.abs(err).max():.2f} m max")
    print(f"{out_path}: {len(header) + len(data)} bytes")


def convert(in_dir, out_path):
    import numpy as np
    cache = os.path.join(in_dir, "resampled.npy")
    if os.path.exists(cache):
        height = np.load(cache)
    else:
        height = resample(load(in_dir))
        np.save(cache, height)
    height = remove_modern_structures(height)
    write(height, UNIT, QUANT, out_path)


def download_outer(out_dir):
    os.makedirs(out_dir, exist_ok=True)
    for name in OUTER_TILES:
        with urllib.request.urlopen(OUTER_URL.format(name), timeout=200) as f:
            data = f.read()
        with open(os.path.join(out_dir, name + ".tif"), "wb") as f:
            f.write(data)
        print(name)


def geographic(east, north):
    """From UTM zone 33 to longitude and latitude in degrees (Krueger series, better than 1 m)."""
    import numpy as np
    a, n = 6378137.0, 1 / (2 * 298.257222101 - 1)
    radius = a / (1 + n) * (1 + n ** 2 / 4)
    beta = [n / 2 - 2 * n ** 2 / 3, n ** 2 / 48]
    delta = [2 * n - 2 * n ** 2 / 3, 7 * n ** 2 / 3]
    xi, eta = north / (0.9996 * radius), (east - 500000) / (0.9996 * radius)
    xi1 = xi - sum(b * np.sin(2 * k * xi) * np.cosh(2 * k * eta) for k, b in enumerate(beta, 1))
    eta1 = eta - sum(b * np.cos(2 * k * xi) * np.sinh(2 * k * eta) for k, b in enumerate(beta, 1))
    chi = np.arcsin(np.sin(xi1) / np.cosh(eta1))
    lat = chi + sum(d * np.sin(2 * k * chi) for k, d in enumerate(delta, 1))
    return 15 + np.degrees(np.arctan2(np.sinh(eta1), np.cos(xi1))), np.degrees(lat)


def resample_outer(in_dir):
    import numpy as np
    import tifffile
    # side by side from west to east, 800x1200 samples per degree. The first sample is exactly at 12 E, 51 N.
    src = np.hstack([tifffile.imread(os.path.join(in_dir, name + ".tif")) for name in OUTER_TILES]).astype(np.float64)
    step = OUTER_WINDOW / OUTER_SIZE
    i = np.arange(OUTER_SIZE) + 0.5
    east, south = np.meshgrid(WINDOW_E + WINDOW_SIZE / 2 - OUTER_WINDOW / 2 + i * step, i * step)
    north = WINDOW_N + WINDOW_SIZE / 2 + OUTER_WINDOW / 2 - south
    res, weight = 0, 0
    # tent filter which is two samples wide
    offsets = [-0.75, -0.5, -0.25, 0, 0.25, 0.5, 0.75]
    for dy in offsets:
        for dx in offsets:
            lon, lat = geographic(east + dx * step, north + dy * step)
            x, y = (lon - 12) * 800, (51 - lat) * 1200
            ix, iy = np.floor(x).astype(int), np.floor(y).astype(int)
            tx, ty = x - ix, y - iy
            top = src[iy, ix] * (1 - tx) + src[iy, ix + 1] * tx
            bottom = src[iy + 1, ix] * (1 - tx) + src[iy + 1, ix + 1] * tx
            w = (1 - abs(dx)) * (1 - abs(dy))
            res, weight = res + w * (top * (1 - ty) + bottom * ty), weight + w
    return res / weight


def convert_outer(in_dir, out_path):
    write(resample_outer(in_dir), OUTER_UNIT, OUTER_QUANT, out_path)


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "download":
        download(sys.argv[2])
    elif len(sys.argv) == 4 and sys.argv[1] == "convert":
        convert(sys.argv[2], sys.argv[3])
    elif len(sys.argv) == 3 and sys.argv[1] == "download-outer":
        download_outer(sys.argv[2])
    elif len(sys.argv) == 4 and sys.argv[1] == "convert-outer":
        convert_outer(sys.argv[2], sys.argv[3])
    else:
        sys.exit(__doc__)
