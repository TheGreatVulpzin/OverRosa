"""Encode RGBA points as a DDS file with blocks of S3TC (DXT1 or DXT5), for the pictures of a mod.

The client loads the file as it is (src/client/textures/registry_dds.c) and the video card decodes the blocks, so the picture takes a
quarter of the memory of a PNG that was decoded (DXT5) or an eighth (DXT1), and it can carry a chain of smaller levels for far views.
The rules for the file are in src/common/media_check.c (media_check_dds): DXT1 or DXT5, sides from 1 to 4096, at most 13 levels, and no
bytes after the last level.

The work needs numpy. A tool that has no numpy keeps the PNG. The encoder fits two end points to each block of 4 by 4 points along the
main axis of its colors, rounds them to 5, 6 and 5 bits, picks the nearest of the four colors for each point and then refines the end
points once by least squares. It is slower than the encoders of the game industry that search for the best end points, and it is
better than the range fit that a video card driver does when it compresses at run time.

Public functions: encode_dds(rgba, width, height, levels=True, alpha=None) and decode_level(blocks, width, height, fourcc).
"""
import struct

try:
    import numpy as np
except ImportError:  # the tools that call this module test for it
    np = None

HEADER_SIZE = 128
MAX_SIDE = 4096
MAX_LEVELS = 13


class DdsError(ValueError):
    pass


def available():
    return np is not None


def level_count(width, height):
    count = 1
    side = max(width, height)
    while side > 1:
        side //= 2
        count += 1
    return count


def level_size(width, height, fourcc):
    return ((width + 3) // 4) * ((height + 3) // 4) * (8 if fourcc == b"DXT1" else 16)


def downsample(points):
    """One level down: the mean of 2 by 2 points. A side of 1 stays 1. An odd side repeats its last row or column."""
    height, width = points.shape[:2]
    work = points.astype(np.float32)
    if width > 1:
        if width % 2:
            work = np.concatenate([work, work[:, -1:]], axis=1)
        work = (work[:, 0::2] + work[:, 1::2]) / 2.0
    if height > 1:
        if height % 2:
            work = np.concatenate([work, work[-1:]], axis=0)
        work = (work[0::2] + work[1::2]) / 2.0
    return np.floor(work + 0.5).astype(np.uint8)


def to_blocks(points):
    """(h, w, c) -> (blocks, 16, c) in the order of the file: rows of blocks from the top, 16 points of a block row by row."""
    height, width, channels = points.shape
    pad_h, pad_w = -height % 4, -width % 4
    if pad_h or pad_w:
        points = np.pad(points, ((0, pad_h), (0, pad_w), (0, 0)), mode="edge")
    height, width = points.shape[:2]
    cut = points.reshape(height // 4, 4, width // 4, 4, channels).transpose(0, 2, 1, 3, 4)
    return cut.reshape(-1, 16, channels)


def quantize_565(color):
    """Float colors (n, 3) in 0..255 -> 16 bit words and the colors that those words give back."""
    r = np.clip(np.floor(color[:, 0] * 31.0 / 255.0 + 0.5), 0, 31).astype(np.int32)
    g = np.clip(np.floor(color[:, 1] * 63.0 / 255.0 + 0.5), 0, 63).astype(np.int32)
    b = np.clip(np.floor(color[:, 2] * 31.0 / 255.0 + 0.5), 0, 31).astype(np.int32)
    word = (r << 11) | (g << 5) | b
    back = np.stack([(r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)], axis=1).astype(np.float32)
    return word, back


def palette_of(back0, back1):
    """The four colors of a block in the mode with the first end point above the second: (n, 4, 3)."""
    return np.stack([back0, back1, (2 * back0 + back1) / 3.0, (back0 + 2 * back1) / 3.0], axis=1)


def choose(colors, palette):
    distance = ((colors[:, :, None, :] - palette[:, None, :, :]) ** 2).sum(axis=3)
    return distance.argmin(axis=2)


def color_blocks(blocks):
    """The color half of a block (8 bytes) for each of the blocks: (n, 16, 3) float colors -> (n, 8) bytes."""
    count = blocks.shape[0]
    mean = blocks.mean(axis=1)
    centered = blocks - mean[:, None, :]
    covariance = np.einsum("npi,npj->nij", centered, centered)
    axis = np.ones((count, 3), dtype=np.float32)
    for _ in range(6):
        axis = np.einsum("nij,nj->ni", covariance, axis)
        norm = np.sqrt((axis ** 2).sum(axis=1, keepdims=True))
        axis = np.where(norm > 1e-6, axis / np.maximum(norm, 1e-6), 1.0 / np.sqrt(3.0))
    along = np.einsum("npi,ni->np", centered, axis)
    low, high = along.min(axis=1), along.max(axis=1)
    inset = (high - low) / 16.0
    low, high = low + inset, high - inset
    end0 = np.clip(mean + axis * high[:, None], 0, 255)
    end1 = np.clip(mean + axis * low[:, None], 0, 255)
    for step in range(2):
        word0, back0 = quantize_565(end0)
        word1, back1 = quantize_565(end1)
        # the mode with four colors needs the first word above the second
        swap = word0 < word1
        word0, word1 = np.where(swap, word1, word0), np.where(swap, word0, word1)
        back0, back1 = np.where(swap[:, None], back1, back0), np.where(swap[:, None], back0, back1)
        index = choose(blocks, palette_of(back0, back1))
        if step == 1:
            break
        # least squares: the points of each block are a + (b - a) * t with t from the index
        t = np.array([0.0, 1.0, 1.0 / 3.0, 2.0 / 3.0], dtype=np.float32)[index]
        alpha, beta = 1.0 - t, t
        aa, bb, ab = (alpha * alpha).sum(1), (beta * beta).sum(1), (alpha * beta).sum(1)
        det = aa * bb - ab * ab
        ok = np.abs(det) > 1e-6
        safe = np.where(ok, det, 1.0)
        ax = np.einsum("np,npc->nc", alpha, blocks)
        bx = np.einsum("np,npc->nc", beta, blocks)
        new0 = (bb[:, None] * ax - ab[:, None] * bx) / safe[:, None]
        new1 = (aa[:, None] * bx - ab[:, None] * ax) / safe[:, None]
        end0 = np.where(ok[:, None], np.clip(new0, 0, 255), end0)
        end1 = np.where(ok[:, None], np.clip(new1, 0, 255), end1)
    # a flat block: both words may be equal, and then the mode has three colors. Keep it at four with the second word one lower when it can.
    equal = word0 == word1
    word1 = np.where(equal & (word1 > 0), word1 - 1, word1)
    word0 = np.where(equal & (word0 == 0), 1, word0)
    flat = equal
    index = np.where(flat[:, None], 0, index)
    bits = np.zeros(count, dtype=np.uint32)
    for i in range(16):
        bits |= index[:, i].astype(np.uint32) << np.uint32(2 * i)
    out = np.zeros((count, 8), dtype=np.uint8)
    out[:, 0] = word0 & 255
    out[:, 1] = word0 >> 8
    out[:, 2] = word1 & 255
    out[:, 3] = word1 >> 8
    for k in range(4):
        out[:, 4 + k] = (bits >> np.uint32(8 * k)) & 255
    return out


def alpha_blocks(alpha):
    """The alpha half of a DXT5 block (8 bytes): (n, 16) alpha values -> (n, 8) bytes."""
    count = alpha.shape[0]
    a0 = alpha.max(axis=1).astype(np.int32)
    a1 = alpha.min(axis=1).astype(np.int32)
    steps = np.arange(8, dtype=np.int32)
    table = np.zeros((count, 8), dtype=np.int32)
    table[:, 0] = a0
    table[:, 1] = a1
    for i in range(1, 7):
        table[:, i + 1] = ((7 - i) * a0 + i * a1) // 7
    distance = np.abs(alpha[:, :, None].astype(np.int32) - table[:, None, :])
    index = distance.argmin(axis=2).astype(np.uint64)
    index = np.where((a0 == a1)[:, None], 0, index).astype(np.uint64)
    bits = np.zeros(count, dtype=np.uint64)
    for i in range(16):
        bits |= index[:, i] << np.uint64(3 * i)
    out = np.zeros((count, 8), dtype=np.uint8)
    out[:, 0] = a0
    out[:, 1] = a1
    for k in range(6):
        out[:, 2 + k] = (bits >> np.uint64(8 * k)) & np.uint64(255)
    del steps
    return out


def encode_level(points, fourcc):
    blocks = to_blocks(points)
    colors = color_blocks(blocks[:, :, :3].astype(np.float32))
    if fourcc == b"DXT1":
        return colors.tobytes()
    both = np.concatenate([alpha_blocks(blocks[:, :, 3]), colors], axis=1)
    return both.tobytes()


def header(width, height, levels, fourcc, first_size):
    flags = 0x1007 | 0x80000 | (0x20000 if levels > 1 else 0)
    caps = 0x1000 | (0x400008 if levels > 1 else 0)
    data = bytearray(HEADER_SIZE)
    data[0:4] = b"DDS "
    struct.pack_into("<IIIIII", data, 4, 124, flags, height, width, first_size, 0)
    struct.pack_into("<I", data, 28, levels)
    struct.pack_into("<IIII", data, 76, 32, 4, 0, 0)
    data[84:88] = fourcc
    struct.pack_into("<I", data, 108, caps)
    return bytes(data)


def encode_dds(rgba, width, height, levels=True, alpha=None):
    """Return the bytes of a DDS file. rgba is width * height * 4 bytes. alpha says if the file is DXT5 (True) or DXT1 (False). None looks at
    the points: DXT5 when one point is not opaque."""
    if np is None:
        raise DdsError("numpy is needed to write a compressed picture")
    if not (1 <= width <= MAX_SIDE and 1 <= height <= MAX_SIDE) or len(rgba) != width * height * 4:
        raise DdsError("the picture has a wrong size")
    points = np.frombuffer(rgba, dtype=np.uint8).reshape(height, width, 4)
    if alpha is None:
        alpha = bool((points[:, :, 3] != 255).any())
    fourcc = b"DXT5" if alpha else b"DXT1"
    count = level_count(width, height) if levels else 1
    body = []
    level = points
    for number in range(count):
        if number:
            level = downsample(level)
        body.append(encode_level(level, fourcc))
    return header(width, height, count, fourcc, len(body[0])) + b"".join(body)


def decode_level(blocks, width, height, fourcc):
    """The plain points of one level, (height, width, 4) uint8. This mirrors src/common/dds_decode.c and serves the tests."""
    bx, by = (width + 3) // 4, (height + 3) // 4
    data = np.frombuffer(blocks, dtype=np.uint8).reshape(by * bx, 8 if fourcc == b"DXT1" else 16)
    color = data if fourcc == b"DXT1" else data[:, 8:]
    c0 = color[:, 0].astype(np.int32) | (color[:, 1].astype(np.int32) << 8)
    c1 = color[:, 2].astype(np.int32) | (color[:, 3].astype(np.int32) << 8)

    def expand(word):
        r, g, b = (word >> 11) & 31, (word >> 5) & 63, word & 31
        return np.stack([(r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)], axis=1).astype(np.int32)

    e0, e1 = expand(c0), expand(c1)
    four = (c0 > c1) | (fourcc == b"DXT5")
    pal = np.zeros((len(data), 4, 4), dtype=np.int32)
    pal[:, 0, :3], pal[:, 1, :3] = e0, e1
    pal[:, :2, 3] = 255
    pal[:, 2, :3] = np.where(four[:, None], (2 * e0 + e1) // 3, (e0 + e1) // 2)
    pal[:, 3, :3] = np.where(four[:, None], (e0 + 2 * e1) // 3, 0)
    pal[:, 2, 3] = 255
    pal[:, 3, 3] = np.where(four, 255, 0)
    bits = sum(color[:, 4 + k].astype(np.uint32) << np.uint32(8 * k) for k in range(4))
    shifts = (2 * np.arange(16)).astype(np.uint32)
    index = ((bits[:, None] >> shifts[None, :]) & 3).astype(np.int64)
    points = np.take_along_axis(pal, index[:, :, None], axis=1)
    if fourcc == b"DXT5":
        a0, a1 = data[:, 0].astype(np.int32), data[:, 1].astype(np.int32)
        table = np.zeros((len(data), 8), dtype=np.int32)
        table[:, 0], table[:, 1] = a0, a1
        big = a0 > a1
        for i in range(1, 7):
            table[:, i + 1] = np.where(big, ((7 - i) * a0 + i * a1) // 7, np.where(i < 5, ((5 - i) * a0 + i * a1) // 5, 0))
        table[:, 6] = np.where(big, table[:, 6], 0)
        table[:, 7] = np.where(big, table[:, 7], 255)
        abits = sum(data[:, 2 + k].astype(np.uint64) << np.uint64(8 * k) for k in range(6))
        ashift = (3 * np.arange(16)).astype(np.uint64)
        aindex = ((abits[:, None] >> ashift[None, :]) & np.uint64(7)).astype(np.int64)
        points[:, :, 3] = np.take_along_axis(table, aindex, axis=1)
    cut = points.astype(np.uint8).reshape(by, bx, 4, 4, 4).transpose(0, 2, 1, 3, 4).reshape(by * 4, bx * 4, 4)
    return cut[:height, :width]
