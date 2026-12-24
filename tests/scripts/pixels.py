# Colores de la captura de game.pz: el juego debajo y la interfaz encima.
import struct, sys, zlib
data = open(sys.argv[1], "rb").read()
at, idat = 8, b""
while at < len(data):
    size, kind = struct.unpack(">I4s", data[at:at + 8])
    body = data[at + 8:at + 8 + size]
    if kind == b"IHDR": width, height, depth, color = struct.unpack(">IIBB", body[:10])
    if kind == b"IDAT": idat += body
    at += size + 12
bpp = {2: 3, 6: 4}[color]
raw, rows, before = zlib.decompress(idat), [], bytes(width * bpp)
for y in range(height):
    start = y * (width * bpp + 1)
    mode, line = raw[start], bytearray(raw[start + 1:start + 1 + width * bpp])
    for i in range(len(line)):
        a = line[i - bpp] if i >= bpp else 0
        b, c = before[i], before[i - bpp] if i >= bpp else 0
        p = a + b - c
        paeth = min((abs(p - a), 0, a), (abs(p - b), 1, b), (abs(p - c), 2, c))[2]
        line[i] = (line[i] + [0, a, b, (a + b) // 2, paeth][mode]) & 255
    rows.append(line)
    before = line
scale = width / 200
bad = 0
CASES = {"game": [
    ("sprite", 40, 40, (255, 0, 0)), ("transparent corner", 60, 60, (32, 32, 32)),
    ("list of sprites", 120, 100, (255, 0, 0)), ("between them", 130, 80, (32, 32, 32)),
    ("camera and opacity", 110, 112, (16, 144, 16)), ("outside the camera rect", 90, 115, (32, 32, 32)),
    ("rectangle", 100, 195, (0, 0, 255)), ("interface on top", 20, 10, (255, 255, 255)),
    ("line", 40, 150, (255, 255, 0)), ("next to the line", 40, 156, (32, 32, 32)),
    ("vertical line", 180, 175, (255, 255, 0)), ("circle", 100, 160, (0, 255, 255)),
    ("corner of the circle", 87, 147, (32, 32, 32)),
    ("background", 180, 60, (32, 32, 32)),
], "contain": [
    ("bar on top", 100, 40, (0, 0, 0)), ("top of the world", 5, 55, (255, 0, 0)),
    ("bottom of the world", 195, 145, (255, 0, 0)), ("bar below", 100, 160, (0, 0, 0)),
], "expand": [("world", 195, 95, (255, 0, 0)), ("more world", 100, 105, (0, 0, 0))]}
for name, x, y, want in CASES[sys.argv[2]]:
    i = int(x * scale) * bpp
    got = tuple(rows[int(y * scale)][i:i + 3])
    if any(abs(g - w) > 2 for g, w in zip(got, want)):
        print("  MAL  %s: %s, not %s" % (name, got, want)); bad = 1
sys.exit(bad)
