"""Rebuild the lab's original, tileable albedo PNG with Python's standard library."""

from pathlib import Path
import struct
import zlib


SIZE = 512


def chunk(kind: bytes, data: bytes) -> bytes:
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)


def make_texture() -> bytes:
    rows = bytearray()
    for y in range(SIZE):
        rows.append(0)  # PNG filter type: none.
        brick_row = y // 64
        local_y = y % 64
        for x in range(SIZE):
            offset_x = (x + 64 * (brick_row % 2)) % SIZE
            brick_column = offset_x // 128
            local_x = offset_x % 128
            # A running-bond brick pattern repeats at both image boundaries.
            mortar = local_y < 5 or local_x < 5
            grain = ((x * 73856093) ^ (y * 19349663)) % 9 - 4
            if mortar:
                rgb = (205 + grain, 197 + grain, 173 + grain)
            else:
                shade = ((brick_row * 17 + brick_column * 31) % 5 - 2) * 5
                bevel = 8 if local_y < 8 or local_x < 8 else (-9 if local_y > 60 or local_x > 124 else 0)
                rgb = (178 + shade + grain + bevel,
                       99 + shade + grain + bevel,
                       54 + shade + grain + bevel)
            rows.extend((*rgb, 255))
    header = struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b"")


if __name__ == "__main__":
    destination = Path(__file__).with_name("pyramid_albedo.png")
    destination.write_bytes(make_texture())
    print(destination)
