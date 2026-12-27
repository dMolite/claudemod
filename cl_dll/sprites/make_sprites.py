"""Creates the particle sprites of the mod, no extra packages needed.

    python make_sprites.py

mod_dust.spr   soft puffs, 4 random shapes      (index alpha, coloured in code)
mod_chip.spr   splinters and shards, 4 shapes   (index alpha, coloured in code)
mod_spark.spr  glowing streak                   (additive)
mod_glow.spr   round glow                       (additive)
mod_laserdot.spr  laser dot of the rocket launcher (additive, red)
mod_fire.spr   burning puffs, 2 shapes with 12 frames each (additive, fire colours)
mod_smoke.spr  billowing smoke, 4 shapes         (index alpha, coloured in code)
mod_bubble.spr air bubble under water            (additive)
mod_muzzle.spr muzzle flame from behind: 4 stars, 4 balls (additive, flame colours)
mod_muzzlejet.spr muzzle flame from the side, muzzle at the bottom, 4 shapes (additive, flame colours)
mod_blood.spr  splash, 4 shapes                  (index alpha, coloured in code)
mod_blooddrop.spr drop with a tail               (index alpha, coloured in code)
"""
import math
import os
import random
import struct

ADDITIVE = 1
INDEXALPHA = 2


def write_sprite(name, size, tex_format, frames, palette=None):
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), name)
    with open(path, "wb") as f:
        f.write(struct.pack("<4siiifiiifi", b"IDSP", 2, 2, tex_format,
                            size * 0.7071, size, size, len(frames), 0.0, 1))
        f.write(struct.pack("<h", 256))
        if palette:
            f.write(bytes(palette))
        elif tex_format == INDEXALPHA:
            f.write(bytes([255] * 768))
        else:
            f.write(bytes(v for i in range(256) for v in (i, i, i)))
        for frame in frames:
            f.write(struct.pack("<iiiii", 0, -size // 2, size // 2, size, size))
            f.write(bytes(max(0, min(255, int(v * 255 + 0.5))) for v in frame))


def smooth(a, b, x):
    t = max(0.0, min(1.0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


def noise(rng, size, cells):
    g = [[rng.random() for _ in range(cells + 1)] for _ in range(cells + 1)]
    out = []
    for y in range(size):
        for x in range(size):
            fx, fy = x * cells / size, y * cells / size
            ix, iy = int(fx), int(fy)
            tx, ty = smooth(0, 1, fx - ix), smooth(0, 1, fy - iy)
            a = g[iy][ix] * (1 - tx) + g[iy][ix + 1] * tx
            b = g[iy + 1][ix] * (1 - tx) + g[iy + 1][ix + 1] * tx
            out.append(a * (1 - ty) + b * ty)
    return out


def dust(rng, size):
    layers = [(noise(rng, size, c), w) for c, w in ((4, 0.5), (8, 0.3), (16, 0.2))]
    out = []
    for i in range(size * size):
        x, y = (i % size + 0.5) / size * 2 - 1, (i // size + 0.5) / size * 2 - 1
        n = sum(layer[i] * w for layer, w in layers)
        r = math.hypot(x, y)
        out.append(smooth(1.0, 0.1, r + (n - 0.5) * 0.7) * (0.7 + 0.6 * n) * smooth(1.0, 0.8, r)
                   if r < 1 else 0.0)
    return out


def chip(rng, size, corners, stretch):
    pts = []
    for i in range(corners):
        a = (i + rng.uniform(-0.3, 0.3)) / corners * 2 * math.pi
        r = rng.uniform(0.55, 0.85)
        pts.append((math.cos(a) * r * stretch, math.sin(a) * r))
    out = []
    for i in range(size * size):
        hits = 0
        for s in range(16):
            x = (i % size + (s % 4 + 0.5) / 4) / size * 2 - 1
            y = (i // size + (s // 4 + 0.5) / 4) / size * 2 - 1
            inside = False
            for k in range(corners):
                (x1, y1), (x2, y2) = pts[k], pts[k - 1]
                if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1:
                    inside = not inside
            hits += inside
        out.append(hits / 16)
    return out


def spark(size):
    out = []
    for i in range(size * size):
        x, y = (i % size + 0.5) / size * 2 - 1, (i // size + 0.5) / size
        # bright head at the top, thin tail at the bottom
        width = 0.12 + 0.5 * (1 - y)
        fall = max(0.0, 1 - abs(x) / width) ** 2
        out.append(fall * smooth(0.0, 0.12, y) * (1 - y) ** 0.7)
    return out


def glow(size):
    out = []
    for i in range(size * size):
        r = math.hypot((i % size + 0.5) / size * 2 - 1, (i // size + 0.5) / size * 2 - 1)
        out.append(max(0.0, 1 - r) ** 2.5)
    return out


def laser_dot(size):
    out = []
    for i in range(size * size):
        r = math.hypot((i % size + 0.5) / size * 2 - 1, (i // size + 0.5) / size * 2 - 1)
        core = smooth(0.42, 0.2, r)
        halo = max(0.0, 1 - r) ** 2.2
        out.append(min(1.0, 0.62 * core + 0.38 * smooth(0.24, 0.0, r) + 0.42 * halo * (1 - core)))
    return out


def laser_palette():
    # black, red, then almost white for the core
    out = []
    for i in range(256):
        v = i / 255
        out += [int(255 * min(1.0, v / 0.6)), int(225 * smooth(0.6, 1.0, v) + 18 * v), int(205 * smooth(0.6, 1.0, v) + 12 * v)]
    return out



def perlin(rng, cells):
    # gradient noise, returns a function for x, y from 0 to 1, about -0.7 to 0.7
    grid = [[rng.uniform(0, 2 * math.pi) for _ in range(cells)] for _ in range(cells)]

    def at(x, y):
        fx, fy = x * cells, y * cells
        ix, iy = math.floor(fx), math.floor(fy)
        dx, dy = fx - ix, fy - iy

        def corner(cx, cy):
            a = grid[(iy + cy) % cells][(ix + cx) % cells]
            return math.cos(a) * (dx - cx) + math.sin(a) * (dy - cy)

        tx, ty = smooth(0, 1, dx), smooth(0, 1, dy)
        top = corner(0, 0) * (1 - tx) + corner(1, 0) * tx
        bottom = corner(0, 1) * (1 - tx) + corner(1, 1) * tx
        return top * (1 - ty) + bottom * ty

    return at


def billow(rng, size, warp):
    # round lumps with dark creases between them, bent by a second noise, about 0 to 1
    wx, wy = perlin(rng, 4), perlin(rng, 4)
    layers = [(perlin(rng, c), w) for c, w in ((4, 0.5), (8, 0.28), (16, 0.15), (32, 0.07))]
    out = []
    for i in range(size * size):
        x, y = (i % size + 0.5) / size, (i // size + 0.5) / size
        u, v = x + warp * wx(x, y), y + warp * wy(x, y)
        out.append(min(1.0, sum(abs(at(u, v)) * w for at, w in layers) * 2.6))
    return out


def fire(rng, size, count):
    # Two noise fields blend into each other while the puff burns away from the edge
    first, second = billow(rng, size, 0.12), billow(rng, size, 0.12)
    frames = []
    for k in range(count):
        t = k / (count - 1)
        out = []
        for i in range(size * size):
            r = math.hypot((i % size + 0.5) / size * 2 - 1, (i // size + 0.5) / size * 2 - 1)
            n = first[i] * (1 - t) + second[i] * t
            body = 1.25 - 1.15 * r + (n - 0.5) * 1.3
            heat = smooth(0.15 + 0.95 * t, 1.15 + 0.75 * t, body)
            out.append(heat * (1 - 0.45 * t) * smooth(1.0, 0.7, r))
        frames.append(out)
    return frames


def fire_palette():
    # black, dark red, orange, yellow, almost white
    stops = [(0.0, (0, 0, 0)), (0.25, (105, 22, 4)), (0.5, (225, 88, 14)), (0.75, (255, 176, 62)), (1.0, (255, 238, 190))]
    out = []
    for i in range(256):
        v = i / 255
        for (a, ca), (b, cb) in zip(stops, stops[1:]):
            if a <= v <= b:
                t = (v - a) / (b - a)
                out += [int(x + (y - x) * t) for x, y in zip(ca, cb)]
                break
    return out


def smoke(rng, size):
    lumps = billow(rng, size, 0.1)
    out = []
    for i in range(size * size):
        r = math.hypot((i % size + 0.5) / size * 2 - 1, (i // size + 0.5) / size * 2 - 1)
        body = smooth(1.0, 0.15, r + (0.5 - lumps[i]) * 0.55)
        out.append(body * (0.62 + 0.42 * lumps[i]) * smooth(1.0, 0.75, r))
    return out


def bubble(size):
    out = []
    for i in range(size * size):
        x, y = (i % size + 0.5) / size * 2 - 1, (i // size + 0.5) / size * 2 - 1
        r = math.hypot(x, y)
        ring = smooth(0.55, 0.78, r) * smooth(0.95, 0.82, r)
        shine = max(0.0, 1 - math.hypot(x + 0.35, y + 0.35) / 0.3) ** 1.5
        out.append(min(1.0, 0.75 * ring + 0.9 * shine + (0.12 if r < 0.8 else 0.0)))
    return out


def muzzle(rng, size, prongs):
    # gas bursting out of the muzzle, seen from behind. No prongs = a ball with ragged edges
    lumps = billow(rng, size, 0.16)
    start = rng.uniform(0, 2 * math.pi)
    rays = [(start + (k + rng.uniform(-0.22, 0.22)) / prongs * 2 * math.pi, rng.uniform(0.6, 0.98), rng.uniform(0.1, 0.17))
            for k in range(prongs)]
    out = []
    for i in range(size * size):
        x, y = (i % size + 0.5) / size * 2 - 1, (i // size + 0.5) / size * 2 - 1
        r = math.hypot(x, y)
        n = lumps[i] - 0.5
        if prongs:
            v = 0.95 * max(0.0, 1 - r / 0.42) ** 1.2
            rough = 1.0
        else:
            # smooth in the middle, noise only eats into the edge
            v = 1.1 * smooth(0.98, 0.0, r - n * 0.95 * smooth(0.1, 0.7, r)) ** 1.5
            rough = smooth(0.15, 0.8, r)
        for a, length, width in rays:
            along = (x * math.cos(a) + y * math.sin(a)) / length
            if 0 < along < 1:
                side = abs(-x * math.sin(a) + y * math.cos(a) + n * 0.12)
                w = width * (0.35 + 1.6 * along) * (1 - along) ** 0.6 + 0.01
                v += 0.8 * (1 - along) ** 0.75 * math.exp(-(side / w) ** 2)
        out.append(min(1.0, v * (1 - 0.2 * rough + 0.7 * n * rough)) * smooth(1.0, 0.8, r))
    return out


def muzzle_jet(rng, size):
    # from the side: starts thin at the bottom, gets thick and ends in ragged tongues
    lumps = billow(rng, size, 0.18)
    bend, phase = rng.uniform(-0.1, 0.1), rng.uniform(0, 6)
    out = []
    for i in range(size * size):
        x, y = (i % size + 0.5) / size * 2 - 1, 1 - (i // size + 0.5) / size
        n = lumps[i] - 0.5
        x += bend * math.sin(phase + 4 * y) * y + n * 0.35 * y
        width = 0.1 + 0.42 * smooth(-0.1, 0.45, y) * smooth(1.1, 0.4, y + n * 0.5)
        side = max(0.0, 1 - (abs(x) / width) ** 1.6)
        v = side * (1.1 - 0.95 * smooth(0.1, 1.0, y - n * 0.35 * smooth(0.1, 0.6, y))) * smooth(0.0, 0.06, y) * smooth(1.0, 0.88, y)
        out.append(min(1.0, v))
    return out


def flame_palette():
    # hotter than the fire of explosions: black, orange, yellow, almost white
    stops = [(0.0, (0, 0, 0)), (0.2, (92, 28, 5)), (0.45, (232, 112, 22)), (0.7, (255, 196, 88)), (1.0, (255, 246, 214))]
    out = []
    for i in range(256):
        v = i / 255
        for (a, ca), (b, cb) in zip(stops, stops[1:]):
            if a <= v <= b:
                t = (v - a) / (b - a)
                out += [int(x + (y - x) * t) for x, y in zip(ca, cb)]
                break
    return out


def splash(rng, size):
    # ragged middle with thin strings and drops thrown outwards
    lumps = billow(rng, size, 0.14)
    strings = [(rng.uniform(0, 2 * math.pi), rng.uniform(0.45, 0.95), rng.uniform(0.03, 0.08)) for _ in range(13)]
    drops = []
    for _ in range(26):
        a, r = rng.uniform(0, 2 * math.pi), rng.uniform(0.45, 0.9)
        drops.append((math.cos(a) * r, math.sin(a) * r, rng.uniform(0.02, 0.055)))
    out = []
    for i in range(size * size):
        x, y = (i % size + 0.5) / size * 2 - 1, (i // size + 0.5) / size * 2 - 1
        r, n = math.hypot(x, y), lumps[i] - 0.5
        v = 0.85 * smooth(0.52, 0.12, r - n * 0.5)
        for a, length, width in strings:
            along = (x * math.cos(a) + y * math.sin(a)) / length
            if 0 < along < 1:
                side = abs(-x * math.sin(a) + y * math.cos(a) + n * 0.09)
                v = max(v, smooth(1.0, 0.3, side / (width * (1 - 0.7 * along))) * (1 - 0.45 * along))
        for dx, dy, dr in drops:
            v = max(v, 0.85 * smooth(1.3, 0.6, math.hypot(x - dx, y - dy) / dr))
        out.append(v * smooth(1.0, 0.85, r))
    return out


def blood_drop(size):
    out = []
    for i in range(size * size):
        x, y = (i % size + 0.5) / size * 2 - 1, (i // size + 0.5) / size
        # round head at the top, the tail gets thin and fades
        width = 0.75 * (math.sqrt(max(0.0, 1 - ((0.2 - y) / 0.2) ** 2)) if y < 0.2 else (1 - (y - 0.2) / 0.8) ** 1.2) + 0.001
        out.append(smooth(1.0, 0.5, abs(x) / width) * (1 - 0.6 * y))
    return out


rng = random.Random(25)
write_sprite("mod_dust.spr", 64, INDEXALPHA, [dust(rng, 64) for _ in range(4)])
write_sprite("mod_chip.spr", 32, INDEXALPHA,
             [chip(rng, 32, 5, 1.0), chip(rng, 32, 6, 0.8), chip(rng, 32, 4, 0.35), chip(rng, 32, 5, 0.25)])
write_sprite("mod_spark.spr", 32, ADDITIVE, [spark(32)])
write_sprite("mod_glow.spr", 32, ADDITIVE, [glow(32)])
write_sprite("mod_laserdot.spr", 32, ADDITIVE, [laser_dot(32)], laser_palette())

rng = random.Random(98)
write_sprite("mod_fire.spr", 128, ADDITIVE, fire(rng, 128, 12) + fire(rng, 128, 12), fire_palette())
write_sprite("mod_smoke.spr", 128, INDEXALPHA, [smoke(rng, 128) for _ in range(4)])
write_sprite("mod_bubble.spr", 32, ADDITIVE, [bubble(32)])

rng = random.Random(357)
write_sprite("mod_muzzle.spr", 128, ADDITIVE,
             [muzzle(rng, 128, p) for p in (3, 4, 5, 4)] + [muzzle(rng, 128, 0) for _ in range(4)], flame_palette())
write_sprite("mod_muzzlejet.spr", 128, ADDITIVE, [muzzle_jet(rng, 128) for _ in range(4)], flame_palette())

rng = random.Random(247)
write_sprite("mod_blood.spr", 128, INDEXALPHA, [splash(rng, 128) for _ in range(4)])
write_sprite("mod_blooddrop.spr", 32, INDEXALPHA, [blood_drop(32)])
