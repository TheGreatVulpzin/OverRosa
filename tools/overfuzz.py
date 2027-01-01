#!/usr/bin/env python3
"""OverFuzz in a terminal: build the fuzzers of OverRosa with clang and run them.

The Windows console is tools/overfuzz.ps1. This program does the same jobs on Linux, with
the same targets, seeds and limits. The screen shows every job of the stream, and libFuzzer
redraws the numbers as they arrive. The corpus stays in build/fuzz_<target>/corpus. A crash
leaves a file crash-* in build/fuzz_<target>.

A run of many hours needs a terminal that stays open. Start the program in tmux or screen,
or in the container of docs/vps.md. Attach to the container over SSH to watch the screen.

Configuration, first value wins:
    1. the command line
    2. the environment: OVERFUZZ_MINUTES, OVERFUZZ_TARGET, OVERFUZZ_PRIORITY,
       OVERFUZZ_MEMORY, OVERFUZZ_CONFIG
    3. overfuzz.ini in the repository root, or the file of --config
    4. the defaults: 30 minutes, all targets, priority below, 1024 MB

Usage:
    python3 tools/overfuzz.py --minutes 30
    python3 tools/overfuzz.py --target wire --minutes 10
    python3 tools/overfuzz.py --minutes 480 --memory 512
    python3 tools/overfuzz.py --build-only
    python3 tools/overfuzz.py --plain --minutes 480

Keys: Q stops the job and keeps the corpus. Ctrl+C does the same.

Requires: clang with libFuzzer and AddressSanitizer (sudo apt install clang g++-multilib), python3.
"""
import argparse
import codecs
import os
import queue
import re
import select
import shutil
import signal
import subprocess
import sys
import threading
import time
from collections import deque
from pathlib import Path

VERSION = 'V1.1'
REPO = Path(__file__).resolve().parent.parent
BUILD = REPO / 'build'
CONFIG_NAME = 'overfuzz.ini'
REPORT_WIDTH = 72
MIN_COLUMNS = 76
MIN_ROWS = 23

SETTINGS = {'minutes': 30, 'target': 'all', 'priority': 'below', 'memory': 1024}
ENVIRONMENT = {
    'minutes': 'OVERFUZZ_MINUTES',
    'target': 'OVERFUZZ_TARGET',
    'priority': 'OVERFUZZ_PRIORITY',
    'memory': 'OVERFUZZ_MEMORY',
}

GREEN = '\x1b[32m'
DIM = '\x1b[2;32m'
ALERT = '\x1b[31m'
BRIGHT = '\x1b[97m'
YELLOW = '\x1b[33m'
BOLD_GREEN = '\x1b[1;32m'
REVERSE = '\x1b[7m'
RESET = '\x1b[0m'

PRIORITY_NICE = {'idle': 19, 'below': 10, 'normal': 0}

STATS_LINE = re.compile(
    r'^#(\d+)\s+(\w+)(?:\s+cov: (\d+))?\s+ft: (\d+) corp: (\d+)/(\S+)'
    r'(?:.*?exec/s: (\d+))?(?:.*?rss: (\d+)Mb)?'
)


class Target:
    """One fuzz target: its harness, its sources and the longest input."""

    def __init__(self, title, harness, sources, max_len=4096, includes=(), defines=(), x86=False):
        self.title = title
        self.harness = harness
        self.sources = sources
        self.max_len = max_len
        self.includes = includes
        self.defines = defines
        self.x86 = x86


TARGETS = {
    'offer': Target('OFFER READER', 'fuzz_offer.c', (
        'src/common/name_rules.c', 'src/common/asset_slots.c', 'src/common/offer.c',
        'src/common/json_read.c')),
    'request': Target('REQUEST AND WIRE READERS', 'fuzz_request.c', (
        'src/host/host_request.c', 'src/common/json_read.c', 'src/common/wire.c', 'src/common/utf8.c')),
    'head': Target('HTTP HEAD READER', 'fuzz_head.c', ('src/host/host_head.c',)),
    'media': Target('MODEL, SOUND, PICTURE, COMPRESSED PICTURE RULES', 'fuzz_media.c', (
        'src/common/media_check.c', 'src/common/skin_pose.c', 'src/common/dds_decode.c', 'src/common/mod_names.c', 'src/common/mod_keys.c', 'src/common/mod_lines.c', 'src/common/mod_records.c', 'src/common/mod_package.c', 'src/common/mod_options.c', 'src/common/mod_resolve.c', 'src/common/mod_build.c', 'src/common/game_records.c', 'src/common/mod_parts.c', 'src/common/mod_mounts.c', 'src/common/mod_containers.c', 'src/common/mod_condition.c', 'src/common/mod_types.c', 'src/common/entity_look.c', 'src/common/mod_states.c', 'src/common/item_records.c', 'src/common/bullet_records.c', 'src/common/vehicle_records.c', 'src/common/prop_records.c', 'src/common/status_records.c', 'src/common/shop_records.c', 'src/common/team_records.c', 'src/common/mission_records.c', 'src/common/map_place.c', 'src/common/map_records.c', 'src/common/body_records.c', 'src/common/effect_records.c', 'src/common/sound_records.c', 'src/common/ui_records.c', 'src/common/combat_records.c', 'src/common/sky_records.c', 'src/common/key_codes.c', 'src/common/input_records.c', 'src/common/mod_inputs.c', 'src/common/action_records.c', 'src/common/mod_message.c', 'src/common/item_catalog.c', 'src/common/bullet_catalog.c', 'src/common/vehicle_catalog.c', 'src/common/prop_catalog.c', 'src/common/status_catalog.c', 'src/common/shop_catalog.c', 'src/common/body_catalog.c', 'src/common/effect_catalog.c', 'src/common/sound_catalog.c', 'src/common/name_rules.c', 'src/common/map_check.c', 'src/common/building_chunks.c', 'src/common/city_chunks.c', 'src/common/block_chunks.c', 'src/common/chunk_file.c'),
        max_len=65536),
    'host': Target('HOST MODULE', 'fuzz_host.c', (
        'src/host/host.c', 'src/host/host_request.c', 'src/host/host_catalog.c',
        'src/host/host_offer.c', 'src/host/host_bodies.c', 'src/host/host_refs.c', 'src/host/host_records.c', 'src/common/wire.c', 'src/common/utf8.c', 'src/common/offer.c',
        'src/common/json_read.c', 'src/common/sha256.c', 'src/common/asset_registry.c',
        'src/common/asset_slots.c', 'src/common/name_rules.c', 'src/common/mod_manifest.c',
        'src/common/media_check.c', 'src/common/mod_names.c', 'src/common/mod_keys.c', 'src/common/mod_lines.c', 'src/common/mod_records.c', 'src/common/mod_package.c', 'src/common/mod_options.c', 'src/common/mod_resolve.c', 'src/common/mod_build.c', 'src/common/game_records.c', 'src/common/mod_parts.c', 'src/common/mod_mounts.c', 'src/common/mod_containers.c', 'src/common/mod_condition.c', 'src/common/mod_types.c', 'src/common/entity_look.c', 'src/common/mod_states.c', 'src/common/item_records.c', 'src/common/bullet_records.c', 'src/common/vehicle_records.c', 'src/common/prop_records.c', 'src/common/status_records.c', 'src/common/shop_records.c', 'src/common/team_records.c', 'src/common/mission_records.c', 'src/common/map_place.c', 'src/common/map_records.c', 'src/common/body_records.c', 'src/common/effect_records.c', 'src/common/sound_records.c', 'src/common/ui_records.c', 'src/common/combat_records.c', 'src/common/sky_records.c', 'src/common/key_codes.c', 'src/common/input_records.c', 'src/common/mod_inputs.c', 'src/common/action_records.c', 'src/common/mod_message.c', 'src/common/item_catalog.c', 'src/common/bullet_catalog.c', 'src/common/vehicle_catalog.c', 'src/common/prop_catalog.c', 'src/common/status_catalog.c', 'src/common/shop_catalog.c', 'src/common/body_catalog.c', 'src/common/effect_catalog.c', 'src/common/sound_catalog.c', 'src/common/map_check.c', 'src/common/building_chunks.c', 'src/common/city_chunks.c', 'src/common/block_chunks.c', 'src/common/chunk_file.c')),
    'mods': Target('NEEDS, PATCHES AND RECORDS FILE OF THE MODS', 'fuzz_mods.c', (
        'src/common/mod_package.c', 'src/common/mod_options.c', 'src/common/mod_resolve.c', 'src/common/mod_build.c', 'src/common/game_records.c', 'src/common/mod_lines.c', 'src/common/mod_names.c', 'src/common/mod_keys.c',
        'src/common/mod_records.c', 'src/common/mod_parts.c', 'src/common/mod_mounts.c', 'src/common/mod_containers.c', 'src/common/mod_condition.c', 'src/common/mod_types.c', 'src/common/mod_message.c', 'src/common/entity_look.c', 'src/common/mod_states.c',
        'src/common/item_records.c', 'src/common/bullet_records.c', 'src/common/vehicle_records.c', 'src/common/prop_records.c', 'src/common/status_records.c', 'src/common/shop_records.c', 'src/common/team_records.c', 'src/common/mission_records.c', 'src/common/map_place.c', 'src/common/map_records.c', 'src/common/body_records.c',
        'src/common/effect_records.c', 'src/common/sound_records.c', 'src/common/ui_records.c', 'src/common/combat_records.c', 'src/common/sky_records.c', 'src/common/key_codes.c', 'src/common/input_records.c', 'src/common/mod_inputs.c', 'src/common/action_records.c', 'src/common/name_rules.c'),
        max_len=16384),
    'wire': Target('GAME PACKET READERS', 'fuzz_wire.c', ('src/common/wire.c', 'src/common/utf8.c',)),
    'image': Target('PNG DECODER OF THE CLIENT', 'fuzz_image.c', (
        'src/client/image/png.c', 'src/client/image/zlib.c', 'src/client/image/io.c', 'src/client/image/load.c',
        'src/client/image/load_limited.c', 'src/client/image/texts.c', 'src/client/data/image.c', 'src/common/media_check.c'),
        max_len=65536, includes=('src/client', 'src/client/native', 'src/include', 'src/platform', 'src/common'), defines=('SR_CLIENT_NATIVE', 'SR_OVERROSA_TABLES', '_CRT_SECURE_NO_WARNINGS'), x86=True),
    'ogg': Target('OGG DECODER OF THE CLIENT', 'fuzz_ogg.c', (
        'src/client/audio/ogg_decode.c', 'src/client/audio/ogg_memory.c', 'src/common/media_check.c') + tuple(
        sorted(p.relative_to(REPO).as_posix() for p in (REPO / 'third_party' / 'vorbis').glob('*/*.c'))),
        max_len=65536, includes=('third_party/vorbis/include', 'src/client', 'src/common'), x86=True),
    # The harness holds src/script/script_vm.c.
    'script': Target('SCRIPTS OF MODS (LUA)', 'fuzz_script.c', tuple(
        sorted(p.relative_to(REPO).as_posix() for p in (REPO / 'third_party' / 'lua' / 'src').glob('*.c'))),
        max_len=16384, includes=('third_party/lua/src', 'src/script')),
}

ORDER = ('offer', 'request', 'head', 'media', 'host', 'mods', 'wire', 'image', 'ogg', 'script')


def glyphs():
    """Box and bar characters for the encoding of the terminal."""
    utf8 = False
    try:
        utf8 = codecs.lookup(sys.stdout.encoding or 'ascii').name == 'utf-8'
    except LookupError:
        pass
    if utf8:
        return {'h': '\u2500', 'bar': '\u2588', 'empty': '\u2591'}
    return {'h': '-', 'bar': '#', 'empty': '.'}


GLYPH = glyphs()
# ASCII on purpose: the block characters of the sparkline need a font that PuTTY may not have.
SPARK = ' .:-=+*#%@'


class Stats:
    """The numbers that the current fuzzer printed."""

    def __init__(self):
        self.execs = 0
        self.cov = 0
        self.features = 0
        self.corpus = 0
        self.rate = 0
        self.rates = deque(maxlen=6)
        self.rss = 0
        self.last_new = 0.0

    def average_rate(self):
        return int(sum(self.rates) / len(self.rates)) if self.rates else 0


LOG = deque(maxlen=500)


class History:
    """What the previous streams left: the last run and the errors of each job."""

    def __init__(self):
        self.lines = deque(maxlen=200)
        self.last = {}
        self.crashes = {}
        self.error = {}
        self.streams = 0


HISTORY = History()

EVENT_LINE = re.compile(r'^\d{4}-\d\d-\d\d (\d\d:\d\d:\d\d) JOB (\w+) (\w+)(.*)$')
STREAM_LINE = re.compile(r'^\d{4}-\d\d-\d\d (\d\d:\d\d:\d\d) (STREAM .*)$')
COUNT_LINE = re.compile(r'EXECS=(\d+) FT=(\d+) CORPUS=(\d+)')


def load_history():
    """Read the event log, so a new stream starts with the history on the screen."""
    history = History()
    try:
        text = (BUILD / 'overfuzz-events.log').read_text(errors='replace')
    except OSError:
        return history
    for raw in text.splitlines()[-400:]:
        stream = STREAM_LINE.match(raw)
        if stream:
            clock, message = stream.groups()
            history.lines.append((None, clock + ' ' + message))
            if message.startswith('STREAM END'):
                history.streams += 1
            continue
        match = EVENT_LINE.match(raw)
        if not match:
            continue
        clock, name, status, rest = match.groups()
        key = name.lower()
        history.lines.append((None, clock + ' JOB ' + name + ' ' + status + rest))
        if status == 'STARTED':
            continue
        entry = {'status': status, 'execs': 0, 'ft': 0, 'corpus': 0}
        numbers = COUNT_LINE.search(rest)
        if numbers:
            entry.update(execs=int(numbers.group(1)), ft=int(numbers.group(2)),
                         corpus=int(numbers.group(3)))
        history.last[key] = entry
        if status == 'CRASHED':
            history.crashes[key] = history.crashes.get(key, 0) + 1
            parts = rest.strip().split()
            reason = parts[0] if parts else 'CRASH'
            artifact = next((part for part in parts if part.startswith('build/')), '')
            history.error[key] = (reason, artifact)
    return history


def artifact_text(job):
    path = job.artifact
    if path is None:
        return ''
    try:
        path = path.relative_to(REPO)
    except ValueError:
        pass
    return str(path)


class Job:
    """One target in the stream, with its state and its screen data."""

    def __init__(self, number, name, seconds):
        self.number = number
        self.name = name
        self.target = TARGETS[name]
        self.seconds = seconds
        self.status = 'WAITING'
        self.stats = Stats()
        self.elapsed = 0.0
        self.history = deque(maxlen=60)
        self.last_logged = {}
        self.crash = None
        self.artifact = None
        self.log_lines = []

    def log(self, text):
        LOG.append((self.elapsed, time.strftime('%H:%M:%S') + ' JOB '
                    + self.name.upper() + ' ' + text))


def format_time(seconds):
    seconds = max(0, int(seconds))
    return f'{seconds // 3600:02d}:{seconds % 3600 // 60:02d}:{seconds % 60:02d}'


def format_number(value):
    return f'{int(value):,}'


def pad(text, width):
    return str(text)[:width].ljust(width)


def paint(text, color):
    return color + text + RESET


def rule(width, title=''):
    inner = width - 2
    if not title:
        return paint('+' + GLYPH['h'] * inner + '+', DIM)
    label = ' ' + title + ' '
    text = '+' + label + GLYPH['h'] * max(0, inner - len(label))
    return paint(text[:width - 1] + '+', DIM)


def box_line(text, width, color=GREEN):
    return paint('| ' + pad(text, width - 4) + ' |', color)


def scan_rule(width, phase):
    inner = width - 2
    length = 8
    at = phase % max(1, inner - length)
    return (paint('+' + GLYPH['h'] * at, DIM) + paint('=' * length, GREEN)
            + paint(GLYPH['h'] * (inner - at - length) + '+', DIM))


def header_line(width):
    left = 'O V E R F U Z Z  ' + VERSION
    right = 'OVERROSA SECURITY TEST FACILITY   ' + time.strftime('%H:%M:%S')
    gap = ' ' * max(1, width - 4 - len(left) - len(right))
    return box_line(left + gap + right, width, BOLD_GREEN)


def columns_line(width):
    text = (' ' + f'{"#":>2} {"TARGET":<10} {"STATUS":<11} {"EXECS":>13} '
            f'{"FT":>7} {"CORPUS":>7} {"ERR":>3} {"LEFT":>9}')
    return box_line(text, width, DIM)


def status_color(status):
    if status in ('CRASHED', 'FAILED'):
        return ALERT
    if status == 'STOPPED':
        return YELLOW
    if status == 'RUNNING':
        return GREEN
    if status == 'COMPILING':
        return BRIGHT
    return DIM


def crash_reason(text):
    """A short name for the event that stopped a job."""
    text = (text or '').upper()
    if 'OUT-OF-MEMORY' in text or 'OOM' in text:
        return 'OOM'
    if 'TIMEOUT' in text:
        return 'TIME'
    if 'LEAK' in text:
        return 'LEAK'
    if 'BUFFER-OVERFLOW' in text:
        return 'OOB'
    return 'CRASH'


def status_text(job):
    if job.status in ('RUNNING', 'COMPILING'):
        return job.status + ' ' + '|/-\\'[int(time.monotonic() * 4) % 4]
    if job.status == 'CRASHED':
        return 'ABEND ' + crash_reason(job.crash)
    return job.status


def event(text):
    """Keep one line for each event that matters after the screen is gone."""
    try:
        BUILD.mkdir(parents=True, exist_ok=True)
        with open(BUILD / 'overfuzz-events.log', 'a') as file:
            file.write(time.strftime('%Y-%m-%d %H:%M:%S') + ' ' + text + '\n')
    except OSError:
        pass


def job_line(job, current, width):
    if job.status == 'WAITING':
        last = HISTORY.last.get(job.name)
        if last:
            execs = format_number(last['execs']) if last['execs'] else '-'
            features = format_number(last['ft']) if last['ft'] else '-'
            corpus = format_number(last['corpus']) if last['corpus'] else '-'
        else:
            execs = features = corpus = '-'
    else:
        execs = format_number(job.stats.execs) if job.stats.execs else '-'
        features = format_number(job.stats.features) if job.stats.features else '-'
        corpus = format_number(job.stats.corpus) if job.stats.corpus else '-'
    if job.status in ('RUNNING', 'COMPILING'):
        left = format_time(job.seconds - job.elapsed)
    elif job.status == 'WAITING':
        left = format_time(job.seconds)
    else:
        left = '--:--:--'
    errors = HISTORY.crashes.get(job.name, 0)
    error_text = str(errors)
    marker = '>' if current else ' '
    text = (f'{marker}{job.number:>2} {job.name.upper():<10} {status_text(job):<11} '
            f'{execs:>13} {features:>7} {corpus:>7} {error_text:>3} {left:>9}')
    color = status_color(job.status)
    if current:
        color = REVERSE + color
    return box_line(text, width, color)


def sparkline(history, width):
    if not history:
        return ''
    top = max(1, max(history))
    return ''.join(SPARK[min(len(SPARK) - 1, int(value / top * (len(SPARK) - 1)))]
                   for value in history)[-width:]


def detail(job, count, width, options):
    if job is None:
        return [box_line('', width, DIM) for _ in range(6)]
    head = ('JOB    : FUZZ-' + job.name.upper() + f'-{job.number:02d}').ljust(38)
    target = ('TARGET : ' + job.target.title).ljust(38) + f'(JOB {job.number} OF {count})'
    if job.status == 'WAITING':
        last = HISTORY.last.get(job.name)
        lines = [box_line(head + 'STATUS : WAITING', width, DIM),
                 box_line(target, width, DIM),
                 box_line('CLASS  : ' + options.priority.upper() + ' (BACKGROUND)   LIMIT '
                          + str(options.memory) + ' MB', width, DIM)]
        if last:
            lines.append(box_line(
                'LAST   : ' + last['status']
                + '   EXECS ' + (format_number(last['execs']) if last['execs'] else '-')
                + '   FT ' + (str(last['ft']) if last['ft'] else '-')
                + '   CORPUS ' + (str(last['corpus']) if last['corpus'] else '-'), width, DIM))
        else:
            lines.append(box_line('LAST   : NO RUN YET', width, DIM))
        bar_width = max(10, width - 4 - 8)
        lines.append(box_line('[' + GLYPH['empty'] * bar_width + ']   0%', width, DIM))
        error = HISTORY.error.get(job.name)
        if error:
            lines.append(box_line('LAST ERROR : ' + error[0] + '  ' + error[1], width, ALERT))
        else:
            lines.append(box_line('LAST ERROR : NONE', width, DIM))
        return lines
    color = ALERT if job.status == 'CRASHED' else GREEN
    lines = [box_line(head + 'STATUS : ' + job.status, width, color),
             box_line(target, width, color),
             box_line('CLASS  : ' + options.priority.upper() + ' (BACKGROUND)   LIMIT '
                      + str(options.memory) + ' MB', width, color)]
    lines.append(box_line('ELAPSED ' + format_time(job.elapsed) + '   OF '
                          + format_time(job.seconds) + '   LEFT '
                          + format_time(job.seconds - job.elapsed), width, color))
    bar_width = max(10, width - 4 - 8)
    fraction = min(1.0, job.elapsed / max(1, job.seconds))
    filled = int(fraction * bar_width)
    bar = ('[' + GLYPH['bar'] * filled + GLYPH['empty'] * (bar_width - filled) + '] '
           + f'{int(fraction * 100):3d}%')
    lines.append(box_line(bar, width, color))
    since = format_time(job.elapsed - job.stats.last_new) if job.stats.last_new else '--:--:--'
    summary = (f'EXEC/S {format_number(job.stats.average_rate())}   RSS {job.stats.rss} MB   '
               f'COV {format_number(job.stats.cov)}   FT {format_number(job.stats.features)}   '
               f'NEW {since}')
    lines.append(box_line(summary, width, color))
    return lines


def frame_width(columns):
    return max(48, min(columns - 1, 79))


def render(jobs, current, terminal_columns, height, options):
    width = frame_width(terminal_columns)
    out = [rule(width), header_line(width),
           scan_rule(width, int(time.monotonic() * 6)),
           rule(width, 'JOB STREAM'), columns_line(width)]
    for job in jobs:
        out.append(job_line(job, job.number - 1 == current, width))
    out.append(rule(width))
    job = jobs[current] if 0 <= current < len(jobs) else None
    out.extend(detail(job, len(jobs), width, options))
    out.append(rule(width))
    if height >= 28:
        history = job.history if job is not None else []
        out.append(box_line('THROUGHPUT  ' + sparkline(history, width - 18), width))
        out.append(rule(width))
    out.append(rule(width, 'SYSTEM LOG'))
    free = max(0, height - len(out) - 3)
    entries = list(HISTORY.lines) + list(LOG)
    window = entries[-free:] if free else []
    for _ in range(free - len(window)):
        out.append(box_line('', width))
    for when, text in window:
        if ' *** ' in text:
            color = ALERT
        elif when is None:
            color = DIM
        else:
            elapsed = job.elapsed if job is not None else 0.0
            if elapsed - when < 3:
                color = BRIGHT
            elif elapsed - when < 10:
                color = GREEN
            else:
                color = DIM
        out.append(box_line(' ' + text, width, color))
    out.append(rule(width))
    out.append(box_line('Q = STOP JOB AND KEEP CORPUS   CTRL+C SAME   TMUX: CTRL+B THEN D', width, DIM))
    out.append(rule(width))
    return out[:height]


LETTERS = {
    'O': (' ####  ', '#    # ', '#    # ', '#    # ', ' ####  '),
    'V': ('#    # ', '#    # ', '#    # ', ' #  #  ', '  ##   '),
    'E': ('###### ', '#      ', '#####  ', '#      ', '###### '),
    'R': ('#####  ', '#    # ', '#####  ', '#   #  ', '#    # '),
    'F': ('###### ', '#      ', '#####  ', '#      ', '#      '),
    'U': ('#    # ', '#    # ', '#    # ', '#    # ', ' ####  '),
    'Z': ('###### ', '    #  ', '   #   ', '  #    ', '###### '),
}


def banner_rows(text):
    rows = [''] * 5
    for letter in text:
        pattern = LETTERS.get(letter)
        if pattern is None:
            continue
        for index in range(5):
            rows[index] += pattern[index]
    return rows


def show_boot(screen, terminal, width, height):
    """The green screen of a machine that starts. Any key skips it."""
    rows = banner_rows('OVERFUZZ')
    lines = [''] * max(0, (height - 12) // 2)
    lines += [paint(row.center(width), GREEN) for row in rows]
    lines += ['', paint('OVERROSA SECURITY TEST FACILITY'.center(width), DIM),
              paint((VERSION + '   SYSTEM READY').center(width), DIM)]
    while len(lines) < height:
        lines.append('')
    screen.draw(lines[:height])
    begin = time.monotonic()
    while time.monotonic() - begin < 1.2:
        if terminal.key() is not None:
            break
        time.sleep(0.05)
    screen.clear()


class Screen:
    """A fixed view that rewrites only the lines that changed."""

    def __init__(self, stream=None):
        self.stream = stream or sys.stdout
        self.previous = []

    def draw(self, lines):
        out = []
        if not self.previous:
            out.append('\x1b[H')
            for index, line in enumerate(lines):
                out.append(line + '\x1b[K')
                if index < len(lines) - 1:
                    out.append('\n')
            out.append('\x1b[J')
        else:
            for index, line in enumerate(lines):
                if index < len(self.previous) and self.previous[index] == line:
                    continue
                out.append(f'\x1b[{index + 1};1H' + line + '\x1b[K')
            if len(lines) < len(self.previous):
                out.append(f'\x1b[{len(lines) + 1};1H\x1b[J')
        self.previous = list(lines)
        if out:
            self.stream.write(''.join(out))
            self.stream.flush()

    def clear(self):
        self.stream.write('\x1b[2J\x1b[H')
        self.stream.flush()
        self.previous = []


class Terminal:
    """The terminal: a hidden cursor and one key at a time."""

    def __init__(self):
        self.saved = None
        self.reads_keys = False
        try:
            import termios
            import tty

            self.termios = termios
            self.tty = tty
        except ImportError:
            self.termios = None
            self.tty = None

    def size(self):
        return shutil.get_terminal_size((80, 24))

    def enter(self):
        if self.termios is not None and sys.stdin.isatty():
            self.saved = self.termios.tcgetattr(sys.stdin)
            self.tty.setcbreak(sys.stdin.fileno())
            self.reads_keys = True
        sys.stdout.write('\x1b[?25l')
        sys.stdout.flush()

    def leave(self):
        sys.stdout.write('\x1b[?25h' + RESET)
        sys.stdout.flush()
        if self.saved is not None:
            self.termios.tcsetattr(sys.stdin, self.termios.TCSADRAIN, self.saved)
            self.saved = None
            self.reads_keys = False

    def key(self):
        if not self.reads_keys:
            return None
        if select.select([sys.stdin], [], [], 0)[0]:
            return sys.stdin.read(1)
        return None


def read_ini(path):
    """Read key=value lines. A bad line is left out."""
    values = {}
    try:
        text = Path(path).read_text(errors='replace')
    except OSError:
        return values
    for number, line in enumerate(text.splitlines(), 1):
        line = line.strip()
        if not line or line[0] in '#;':
            continue
        if '=' not in line:
            print(f'{path}:{number}: no "=". The line is left out.', file=sys.stderr)
            continue
        key, value = (part.strip() for part in line.split('=', 1))
        values[key.lower()] = value
    return values


def parse_setting(key, value, source):
    """Check one setting. Return the value, or None after a warning."""
    if key == 'minutes':
        try:
            number = int(value)
        except ValueError:
            print(f'{source}: minutes needs a number. The value stays.', file=sys.stderr)
            return None
        if number < 1:
            print(f'{source}: minutes must be 1 or more. The value stays.', file=sys.stderr)
            return None
        return number
    if key == 'memory':
        try:
            number = int(value)
        except ValueError:
            print(f'{source}: memory needs a number. The value stays.', file=sys.stderr)
            return None
        if number < 64:
            print(f'{source}: memory must be 64 or more. The value stays.', file=sys.stderr)
            return None
        return number
    if key == 'target':
        choices = ('all',) + ORDER
        if value not in choices:
            print(f'{source}: target must be one of {", ".join(choices)}. The value stays.',
                  file=sys.stderr)
            return None
        return value
    if key == 'priority':
        if value not in PRIORITY_NICE:
            print(f'{source}: priority must be idle, below or normal. The value stays.',
                  file=sys.stderr)
            return None
        return value
    print(f'{source}: unknown key {key}. The line is left out.', file=sys.stderr)
    return None


def configure(args):
    values = dict(SETTINGS)
    path = args.config or os.environ.get('OVERFUZZ_CONFIG') or str(REPO / CONFIG_NAME)
    if args.config and not Path(path).is_file():
        print(f'{path}: the file of --config does not exist.', file=sys.stderr)
        raise SystemExit(2)
    for key, value in read_ini(path).items():
        parsed = parse_setting(key, value, path)
        if parsed is not None:
            values[key] = parsed
    for key, name in ENVIRONMENT.items():
        if name in os.environ:
            parsed = parse_setting(key, os.environ[name], 'environment')
            if parsed is not None:
                values[key] = parsed
    for key in SETTINGS:
        given = getattr(args, key)
        if given is not None:
            values[key] = given
    return argparse.Namespace(**values, rebuilt=args.rebuild, build_only=args.build_only,
                              plain=args.plain, no_intro=args.no_intro)


def executable(name):
    return BUILD / ('fuzz_' + name) / ('fuzz_' + name)


def tail(path, count=12):
    try:
        lines = Path(path).read_text(errors='replace').splitlines()
    except OSError:
        return []
    return lines[-count:]


def add_seeds(name, folder):
    """Write the first inputs of a target, as tools/overfuzz.ps1 does."""
    corpus = folder / 'corpus'
    if any(corpus.iterdir()):
        return
    if name == 'offer':
        (corpus / 'seed_none').write_bytes(b'\x00' + b'{"api":1,"status":"none","mods":[]}')
    elif name == 'request':
        limits = (b'{"api":1,"limits":{"file":1000,"mod":2000,"total":3000},'
                  b'"kinds":{"texture":["png"]},"maps":true}')
        (corpus / 'seed_request').write_bytes(b'\x01' + limits)
        ring = bytes([0, 0x37, 0x44, 0x46, 0x50, 0x40, 1, 1, 1, 2, 3, 4, 1, 2, 3, 4, 5, 6, 7, 8,
                      0x92, 0x10])
        (corpus / 'seed_ring').write_bytes(ring)
    elif name == 'head':
        head = (b'POST /overrosa/v1/offer HTTP/1.1\r\nHost: a\r\n'
                b'X-OverRosa-Session: 0123456789abcdef\r\nContent-Length: 12\r\n\r\n')
        (corpus / 'seed_head').write_bytes(head)
        (corpus / 'seed_get').write_bytes(b'GET /overrosa/v1/asset/abc HTTP/1.0\r\n\r\n')
    elif name == 'mods':
        thing = b'type=item\nmass=1\nsize=1, 1, 1\n'
        (corpus / 'seed_mods').write_bytes(b'\x01'.join((
            b'id=a\nversion=1.2\n[option.price]\ntitle=Price\nkind=int\ndefault=7\nmin=0\nmax=9\n',
            b'[gun]\n' + thing + b'price=$price\ntags=rifle\n[mag]\n' + thing + b'fits_in=#rifle, overrosa:uzi\nif=option.price>=3|!option.price\n'
            b'[shape]\ntype=item\ntemplate=true\nsize=1, 2, 3\n[sk]\ntype=item\nparent=gun\nammo=4\nmass*=2\n',
            b'id=b\nversion=1\nrequires=a 1.0, c\noptional=d\n',
            b'[p]\ntype=patch\npatch=a:gun\nprice*=0.5\ntags+=big\n[q]\ntype=patch\npatch=#a:rifle\nmass+=1kg\nif_missing=skip\n'
            b'[t]\ntype=tag\nmembers=a:gun, overrosa:ak47\n[r]\ntype=patch\npatch=overrosa:ak47\nremove=true\n'
            b'[s]\ntype=patch\npatch=overrosa:m16\ngun.recoil*=2\nmodel=overrosa:uzi\n[v]\ntype=patch\npatch=overrosa:town\nmass+=9\n[w]\ntype=vehicle\nparent=overrosa:town\n',
            b'id=c\nversion=1\nafter=a\nconflicts=z\nunsafe_limits=true\n', b'[boom]\ntype=effect\nsound=boom\nif=mod.a|!mod.b\n[x]\ntype=item\nparent=overrosa:ak47\n',
            b'[ak47]\n' + thing)))
        (corpus / 'seed_owner').write_bytes(b'\x01'.join((
            b'id=a\nversion=1\n[option.price]\ntitle=Price\nkind=int\ndefault=7\nmin=0\nmax=9\n[option.color]\ntitle=C\nkind=choice\nchoices=red,blue\ndefault=red\n',
            b'[gun]\n' + thing + b'price=$price\nif=option.color=blue\n', b'[a]\nprice=5\ncolor=blue\nlost=1\n[c]\nx=y\n', b'')))
        (corpus / 'seed_actions').write_bytes(b'\x01'.join((
            b'id=a\nversion=1\n',
            b'[kit]\n' + thing + b'ammo=3\nkeep_when_empty=true\nuse_action=hold\ndrop_action=boom\nuse_effect=overrosa:smoke\n'
            b'[hold]\ntype=action\naction=wait\ntime=2s\nprogress_text=Healing\ncondition=health<100|!dead\nend_condition=on_foot\n'
            b'cancel_events=hurt, move\ncancel_action=boom\nnext=heal\n[heal]\ntype=action\naction=heal\namount=40\nconsume=true\nprice=5\n'
            b'cooldown=1s\nchance=0.5\nrepeat_count=3\nrepeat_delay=1s\nmessage=ok\nfail_action=toss\n'
            b'[boom]\ntype=action\naction=blast\nradius=5m\ndamage=50\ndamage.head=9\npush=3m/s\nstun=1\nbleed_chance=1\n'
            b'[toss]\ntype=action\naction=launch\nentity=kit\nspeed=9m/s\nspread=0.1\ncount=2\n[fill]\ntype=action\naction=refill\ntarget=user\n'
            b'[ball]\ntype=bullet\nparent=overrosa:m16_bullet\nhit_body_action=boom\nexpire_action=toss\nhit_effect=overrosa:dust\n'
            b'[rail]\n' + thing + b'mount.sight=0,1,0\nmount.sight.accepts=dot, kit\nmount.sight.item=dot\nmount.sight.locked=true\nmount.sight.rotation=0,90,0\n'
            b'[dot]\n' + thing + b'fits_in=rail\nfits_mount=sight\nattachment.gun.zoom=4\nattachment.gun.recoil*=0.5\nattachment.gun.fire_delay+=2\n'
            b'attachment.point.muzzle=0,0,-1\nattachment.fire_effect=overrosa:smoke\n[on]\ntype=action\naction=attach\nmount=sight\nentity=dot\n'
            b'[phone]\n' + thing + b'phone.number=4821\n[pass]\n' + thing + b'key.unlocks=owned, bag, overrosa:town, #gate\n[coin]\n' + thing + b'money.value=5\nmoney.max_stack_size=9\n'
            b'[bag]\n' + thing + b'slot_size=2\ncontainer.slots=4\ncontainer.accepts=dot, kit\ncontainer.rejects=rail\ncontainer.condition=other.empty, self.mass<2kg|!self.full\n'
            b'container.max_mass=9kg\ncontainer.max_item_length=1m\ncontainer.nesting=empty\ncontainer.requires_open=true\ncontainer.open_model=lid\ncontainer.locked=true\n'
            b'store_action=shut\nopen_effect=overrosa:smoke\n[shut]\ntype=action\naction=lock\nvalue=toggle\n'
            b'[gate]\ntype=prop\nmass=35\nsize=1,2,0.1\nmodel=x\nprompt=Open\nopen_prompt=Press {use_key}\nlocked_prompt=No\nuse_distance=3m\ndoor.hinge=-0.5,0,0\ndoor.hinge_axis=0,1,0\ndoor.max_angle=100\n'
            b'door.direction=front\ndoor.speed=90\ndoor.spring=2\ndoor.close_delay=5s\ndoor.locked=true\nopen_action=shut\ntags=gate\n'
            b'[crate]\ntype=prop\nmass=9\nsize=1,1,1\nhealth=50\nlifetime=1min\ndestroy_action=boom\ncontainer.slots=4\n[rock]\ntype=prop\nsize=1,1,1\nstatic=true\n'
            b'[ill]\ntype=status\ntitle=Ill\nicon=x\nduration=20s\nstacking=extend\nmax_duration=1min\nwalk_scale=0.7\ndamage_scale.head=2\nscreen_color=0,1,0,0.2\n'
            b'keep_on_death=true\ntick_delay=2s\ntick_action=cure\nstart_effect=overrosa:smoke\n[cure]\ntype=action\naction=remove_status\nstatus=ill\n'
            b'condition=status.ill|!target.status.a:ill\n[infect]\ntype=action\naction=add_status\nstatus=ill\nduration=5s\n', b'')))
        (corpus / 'seed_records').write_bytes(
            b'\x02format=1\n[a:gun]\n' + thing + b'number=27\ngun.bullet=shot\nfire_effect=pop\ngun.fire_mode=burst\ngun.pellets=8\ngun.spread_growth=0.1\n'
            b'gun.ammo_source=internal\ngun.capacity=6\ngun.ammo_item=overrosa:cash\ngun.reload_time=1s\ngun.reload_cancel=fire\nmount.magazine=0, 1, 0\ncontainer.slots=2\ncontainer.requires_open=true\ncontainer.open_model=x\nattachment.gun.recoil*=0.5\n'
            b'[a:shot]\ntype=bullet\nnumber=4\nmass=9g\ndrag=0.004\ncaliber=8mm\nlength=3cm\ndamage_scale.head=2\nbleed_chance=0.5\nlifetime=2s\n[b:pop]\ntype=effect\nnumber=0\nsound=x\n[b:car]\ntype=vehicle\nnumber=128\nparent=overrosa:town\n'
            b'[b:ds]\ntype=body\nnumber=1\nmodel=ds\n[overrosa:uzi]\n' + thing + b'number=8\n[overrosa:town]\ntype=vehicle\nnumber=0\nparent=overrosa:limo\n'
            b'[b:gate]\ntype=prop\nnumber=192\nmass=35\nsize=1,2,0.1\ndoor.hinge=-0.5,0,0\ndoor.max_angle=100\ndoor.spring=2\ndestroy_effect=pop\n'
            b'[b:ill]\ntype=status\nnumber=1\ntitle=Ill\nicon=x\nscreen_color=0,1,0,0.2\nend_effect=pop\n')
    elif name == 'media':
        # Real files from the test client folder start the search. The first byte picks the rule.
        for kind, pattern, first in (('model', '*.csm', 0), ('sound', '*.wav', 1), ('sound', '*.ogg', 7),
                                     ('texture', '*.png', 2)):
            source = BUILD / 'client_test' / kind
            if not source.is_dir():
                continue
            files = [p for p in sorted(source.glob(pattern))
                     if p.is_file() and p.stat().st_size < 60000][:40]
            for file in files:
                (corpus / ('seed_' + kind + '_' + file.name)).write_bytes(
                    bytes([first]) + file.read_bytes())
        # Skinned models (S5c): a model with a skeleton, a skin and a clip, one with the 15 bones of the game, and the converter output of a
        # small rigged file. The pose rule of the client runs on each of them.
        sys.path.insert(0, str(REPO / 'tools'))
        import skin_convert
        import test_skin_convert
        import test_skin_retarget
        (corpus / 'seed_skin_convert').write_bytes(bytes([0]) + skin_convert.convert(test_skin_convert.make_glb()))
        (corpus / 'seed_skin_bones').write_bytes(bytes([0]) + test_skin_retarget.model_file(test_skin_retarget.t_pose()))
        (corpus / 'seed_skin_bones_clip').write_bytes(bytes([0]) + test_skin_retarget.model_file(test_skin_retarget.t_pose(), with_clip=True))
        # Compressed pictures: files of the test client folder when there are some, and small made ones.
        # The first byte 6 picks the rule. A made file has the header of the tool and random blocks.
        import random
        sys.path.insert(0, str(REPO / 'tools'))
        import dds_encode
        source = BUILD / 'client_test' / 'texture'
        for file in (sorted(source.glob('*.dds')) if source.is_dir() else [])[:40]:
            if file.stat().st_size < 60000:
                (corpus / ('seed_dds_' + file.name)).write_bytes(bytes([6]) + file.read_bytes())
        rng = random.Random(1)
        for number, (width, height, levels, fourcc) in enumerate(
                ((8, 8, 1, b'DXT1'), (16, 16, 5, b'DXT5'), (5, 3, 3, b'DXT1'), (64, 32, 7, b'DXT5'), (1, 1, 1, b'DXT5'), (4, 4, 1, b'DXT1'))):
            sizes = []
            w, h = width, height
            for _ in range(levels):
                sizes.append(dds_encode.level_size(w, h, fourcc))
                w, h = max(1, w // 2), max(1, h // 2)
            body = bytes(rng.randrange(256) for _ in range(sum(sizes)))
            (corpus / ('seed_dds_made_%d' % number)).write_bytes(
                bytes([6]) + dds_encode.header(width, height, levels, fourcc, sizes[0]) + body)
    elif name == 'image':
        # Small valid PNG files of the color types the client reads. The first byte picks the path of the decoder.
        import struct
        import zlib

        def chunk(tag, body):
            crc = zlib.crc32(tag + body) & 0xffffffff
            return struct.pack('>I', len(body)) + tag + body + struct.pack('>I', crc)

        def png(width, height, color, channels, palette=None):
            rows = b''.join(b'\x00' + bytes((x * 7 + y * 13) & 0xff for x in range(width * channels)) for y in range(height))
            data = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, color, 0, 0, 0))
            if palette is not None:
                data += chunk(b'PLTE', palette)
            return data + chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b'')

        files = {'gray': png(5, 3, 0, 1), 'rgb': png(8, 8, 2, 3), 'rgba': png(16, 4, 6, 4), 'gray_alpha': png(3, 3, 4, 2),
                 'palette': png(4, 4, 3, 1, bytes(range(48)))}
        for label, data in files.items():
            for first in (0, 1):
                (corpus / ('seed_%s_%d' % (label, first))).write_bytes(bytes([first]) + data)
    elif name == 'ogg':
        # The file of test_ogg.c, from its start and from other places. The first four bytes are the place, and an odd one repeats the file.
        text = (REPO / 'instrumentation' / 'tests' / 'ogg_tone.h').read_text(encoding='utf-8')
        tone = bytes(int(n) for n in re.findall(r'\d+', text[text.index('= {'):]))
        for place in (0, 1, 20000, 60001):
            (corpus / ('seed_tone_%d' % place)).write_bytes(place.to_bytes(4, 'little') + tone)
    elif name == 'script':
        # The scripts of the test, with much or with little memory.
        import ast
        text = (REPO / 'instrumentation' / 'tests' / 'test_script_vm.c').read_text(encoding='utf-8')
        literal = r'"(?:[^"\\\n]|\\.)*"'
        for number, found in enumerate(re.finditer(r'\{ %s,\s*(%s(?:\s*%s)*) \},' % (literal, literal, literal), text)):
            script = ''.join(ast.literal_eval(part) for part in re.findall(literal, found.group(1)))
            (corpus / ('seed_%02d' % number)).write_bytes(bytes([8 if number % 4 == 3 else 255]) + script.encode())
    elif name == 'wire':
        # One good packet of each type: a sound at the listener, a sound at a place (an item), a message.
        magic = bytes([0x37, 0x44, 0x46, 0x50])
        one = bytes([0, 0, 0x80, 0x3f])
        (corpus / 'seed_sound_to').write_bytes(magic + bytes([0x50, 47, 0]) + one + one)
        (corpus / 'seed_sound_at').write_bytes(magic + bytes([0x50, 47, 0]) + one + one + bytes([1, 12]) + bytes(12))
        (corpus / 'seed_widget').write_bytes(
            magic + bytes([0x52, 1, 0, 50, 0, 0, 0]) + b'Hello' + bytes(43))
    else:
        (corpus / 'seed_a').write_bytes(
            bytes([0, 0, 1, 1, 1, 9, 1, 0, 0x11, 3, 0x1b, 1, 2, 3]))
        (corpus / 'seed_b').write_bytes(
            bytes([4, 0, 1, 1, 0, 2, 0, 3, 5, 0x1b, 1, 1, 123, 125]))


def needs_build(name, rebuild):
    path = executable(name)
    if rebuild or not path.exists():
        return True
    built = path.stat().st_mtime
    files = [REPO / 'instrumentation' / 'tests' / TARGETS[name].harness]
    files += [REPO / source for source in TARGETS[name].sources]
    for folder in ('src/common', 'src/host', 'third_party/lua/src'):
        files += list((REPO / folder).glob('*.h'))
    files += list((REPO / 'src/script').iterdir())
    return any(f.stat().st_mtime > built for f in files if f.is_file())


def build_command(clang, name):
    command = [clang, '-g', '-O1', '-fsanitize=fuzzer,address', '-fno-omit-frame-pointer',
               '-I', 'src/common', '-I', 'src/host']
    if TARGETS[name].x86:
        # The headers of the client check the 32 bit layouts. It needs the package g++-multilib.
        command += ['-m32']
    for include in TARGETS[name].includes:
        command += ['-I', include]
    for define in TARGETS[name].defines:
        command += ['-D' + define]
    command += ['instrumentation/tests/' + TARGETS[name].harness]
    command += TARGETS[name].sources
    command += ['-lm', '-o', str(executable(name).relative_to(REPO))]
    return command


def start_build(name):
    """Start the build of one fuzzer. Return (process, log file), or None."""
    folder = BUILD / ('fuzz_' + name)
    (folder / 'corpus').mkdir(parents=True, exist_ok=True)
    clang = shutil.which('clang')
    if clang is None:
        print('clang is not installed. Run: sudo apt install clang', file=sys.stderr)
        return None
    log_file = open(folder / 'build.log', 'wb')
    process = subprocess.Popen(build_command(clang, name), cwd=REPO, stdout=log_file,
                               stderr=subprocess.STDOUT)
    return process, log_file


def build(name, rebuild):
    """Build one fuzzer when a source changed. Return True on success."""
    if not needs_build(name, rebuild):
        (BUILD / ('fuzz_' + name) / 'corpus').mkdir(parents=True, exist_ok=True)
        return True
    started = start_build(name)
    if started is None:
        return False
    process, log_file = started
    process.wait()
    log_file.close()
    return process.returncode == 0


def fuzzer_command(job, options):
    return [str(executable(job.name)), 'corpus',
            '-max_len=' + str(job.target.max_len),
            '-max_total_time=' + str(int(job.seconds)),
            '-rss_limit_mb=' + str(options.memory),
            '-timeout=30',
            '-print_final_stats=1',
            '-artifact_prefix=./']


def fuzzer_environment():
    environment = os.environ.copy()
    options = [part for part in environment.get('ASAN_OPTIONS', '').split(':') if part]
    if not any(part.startswith('detect_leaks=') for part in options):
        # The Windows tool has no LeakSanitizer. A leak is not a crash there, and is not one here.
        options.append('detect_leaks=0')
    environment['ASAN_OPTIONS'] = ':'.join(options)
    return environment


def nice_call(priority):
    value = PRIORITY_NICE[priority]
    if value == 0 or not hasattr(os, 'nice'):
        return None
    return lambda: os.nice(value)


def read_lines(stream, messages):
    # read1 returns the bytes that are ready. read would wait for the full buffer, and the
    # screen would show the same numbers for a minute.
    read = getattr(stream, 'read1', stream.read)
    buffer = ''
    while True:
        chunk = read(4096)
        if not chunk:
            break
        buffer += chunk.decode('utf-8', 'replace')
        parts = re.split(r'[\r\n]', buffer)
        buffer = parts.pop()
        for part in parts:
            if part:
                messages.put(part)
    if buffer:
        messages.put(buffer)


def parse_line(line, stats, logs, last_logged, elapsed, prefix=''):
    """Read one line of libFuzzer. Return the crash text, or None."""
    match = STATS_LINE.match(line)
    if match:
        stats.execs = int(match.group(1))
        kind = match.group(2)
        stats.features = int(match.group(4))
        stats.cov = int(match.group(3)) if match.group(3) else stats.features
        stats.corpus = int(match.group(5))
        if match.group(7):
            stats.rate = int(match.group(7))
            stats.rates.append(stats.rate)
        if match.group(8):
            stats.rss = int(match.group(8))
        stamp = time.strftime('%H:%M:%S')
        label = ' JOB ' + prefix if prefix else ''
        text = None
        if kind == 'NEW':
            stats.last_new = elapsed
            text = stamp + label + ' NEW PATH FOUND    FEATURES=' + str(stats.features) + \
                   ' CORPUS=' + str(stats.corpus)
        elif kind == 'INITED':
            text = stamp + label + ' CORPUS LOADED     FILES=' + str(stats.corpus)
        if text and last_logged.get(kind) != stamp:
            last_logged[kind] = stamp
            logs.append((elapsed, text))
        return None
    if ('ERROR: AddressSanitizer' in line or 'ERROR: libFuzzer' in line
            or 'deadly signal' in line):
        crash = line.strip().upper()
        label = ' JOB ' + prefix if prefix else ''
        logs.append((elapsed, time.strftime('%H:%M:%S') + label + ' *** ' + crash[:50]))
        return crash
    if 'Test unit written to' in line:
        crash = 'CRASH FILE ' + line.split('Test unit written to', 1)[1].strip()
        label = ' JOB ' + prefix if prefix else ''
        logs.append((elapsed, time.strftime('%H:%M:%S') + label + ' *** CRASH INPUT SAVED'))
        return crash
    return None


def newest_artifact(folder, started):
    found = []
    for pattern in ('crash-*', 'oom-*', 'timeout-*', 'leak-*'):
        found += [path for path in folder.glob(pattern)
                  if path.is_file() and path.stat().st_mtime >= started - 1]
    return max(found, key=lambda path: path.stat().st_mtime) if found else None


def end_event(job):
    extra = ''
    if job.status == 'CRASHED':
        extra = ' ' + crash_reason(job.crash)
        if job.artifact is not None:
            extra += ' ' + artifact_text(job)
    event('JOB ' + job.name.upper() + ' ' + job.status + extra +
          ' EXECS=' + str(job.stats.execs) + ' FT=' + str(job.stats.features) +
          ' CORPUS=' + str(job.stats.corpus))


def tick(jobs, current, terminal, screen, options):
    """Draw the screen and return the key that the operator pressed."""
    size = terminal.size()
    screen.draw(render(jobs, current, size.columns, size.lines, options))
    return terminal.key()


def run_job(job, jobs, options, terminal, screen):
    """Run one job with the screen. Return when it ends, crashes or is stopped."""
    folder = BUILD / ('fuzz_' + job.name)
    (folder / 'corpus').mkdir(parents=True, exist_ok=True)
    job.status = 'COMPILING'
    job.log('STARTED')
    event('JOB ' + job.name.upper() + ' STARTED')
    if needs_build(job.name, options.rebuilt):
        started = start_build(job.name)
        if started is None:
            job.status = 'FAILED'
            job.log_lines = ['clang is not installed. Run: sudo apt install clang']
            event('JOB ' + job.name.upper() + ' FAILED: no clang')
            return
        process, log_file = started
        begin = time.monotonic()
        stopped = False
        try:
            while process.poll() is None:
                job.elapsed = time.monotonic() - begin
                if tick(jobs, job.number - 1, terminal, screen, options) in ('q', 'Q'):
                    process.terminate()
                    stopped = True
                    break
                time.sleep(0.1)
        finally:
            if process.poll() is None:
                process.wait()
            log_file.close()
        if stopped:
            job.status = 'STOPPED'
            job.log('STOPPED')
            event('JOB ' + job.name.upper() + ' STOPPED')
            return
        if process.returncode != 0:
            job.status = 'FAILED'
            job.log_lines = tail(folder / 'build.log')
            event('JOB ' + job.name.upper() + ' FAILED: build')
            return

    add_seeds(job.name, folder)
    job.status = 'RUNNING'
    job.elapsed = 0.0
    job.stats = Stats()
    job.history.clear()
    wall = time.time()
    output = open(folder / 'run.out', 'wb')
    process = subprocess.Popen(fuzzer_command(job, options), cwd=folder, stdout=output,
                               stderr=subprocess.PIPE, env=fuzzer_environment(),
                               preexec_fn=nice_call(options.priority),
                               start_new_session=True)
    messages = queue.Queue()
    reader = threading.Thread(target=read_lines, args=(process.stderr, messages), daemon=True)
    reader.start()

    def handle(line, elapsed):
        found = parse_line(line, job.stats, LOG, job.last_logged, elapsed,
                           job.name.upper())
        if found:
            job.crash = found

    begin = time.monotonic()
    next_sample = 0
    stopped = False
    elapsed = 0.0
    try:
        while True:
            now = time.monotonic()
            elapsed = now - begin
            job.elapsed = elapsed
            while True:
                try:
                    line = messages.get_nowait()
                except queue.Empty:
                    break
                handle(line, elapsed)
            if elapsed >= next_sample:
                job.history.append(job.stats.average_rate())
                next_sample = elapsed + 2
            exited = process.poll() is not None
            key = tick(jobs, job.number - 1, terminal, screen, options)
            if exited:
                break
            if job.crash:
                time.sleep(0.6)
                break
            if key in ('q', 'Q'):
                stopped = True
                break
            if elapsed > job.seconds + 120:
                stopped = True
                break
            time.sleep(0.1)
    finally:
        if process.poll() is None:
            process.send_signal(signal.SIGINT)
            try:
                process.wait(8)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
        reader.join(2)
        while True:
            try:
                line = messages.get_nowait()
            except queue.Empty:
                break
            handle(line, elapsed)
        output.close()

    job.artifact = newest_artifact(folder, wall)
    if job.crash or job.artifact is not None:
        job.status = 'CRASHED'
    elif stopped:
        job.status = 'STOPPED'
    else:
        job.status = 'ENDED'
    job.log(job.status)
    if job.status == 'CRASHED':
        HISTORY.crashes[job.name] = HISTORY.crashes.get(job.name, 0) + 1
        HISTORY.error[job.name] = (crash_reason(job.crash), artifact_text(job))
    end_event(job)
    tick(jobs, job.number - 1, terminal, screen, options)


def run_plain(job, options):
    folder = BUILD / ('fuzz_' + job.name)
    (folder / 'corpus').mkdir(parents=True, exist_ok=True)
    job.status = 'COMPILING'
    job.log('STARTED')
    event('JOB ' + job.name.upper() + ' STARTED')
    if not build(job.name, options.rebuilt):
        job.status = 'FAILED'
        job.log_lines = tail(folder / 'build.log')
        event('JOB ' + job.name.upper() + ' FAILED: build')
        return
    add_seeds(job.name, folder)
    job.status = 'RUNNING'
    wall = time.time()
    command = fuzzer_command(job, options)
    print('START ' + ' '.join(command), flush=True)
    process = None
    stopped = False
    try:
        process = subprocess.Popen(command, cwd=folder, env=fuzzer_environment(),
                                   preexec_fn=nice_call(options.priority), start_new_session=True)
        code = process.wait()
    except KeyboardInterrupt:
        if process is not None and process.poll() is None:
            process.send_signal(signal.SIGINT)
            try:
                process.wait(10)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
        stopped = True
        code = 0
    job.artifact = newest_artifact(folder, wall)
    if code == 77 or job.artifact is not None:
        job.status = 'CRASHED'
    elif stopped:
        job.status = 'STOPPED'
    else:
        job.status = 'ENDED'
    job.log(job.status)
    end_event(job)


def report(jobs):
    print('')
    print('OVERFUZZ  JOB REPORT')
    print('-' * REPORT_WIDTH)
    code = 0
    for job in jobs:
        if job.status == 'WAITING':
            continue
        if job.status == 'FAILED':
            code = 8
            print(job.name.upper().ljust(10) + ' BUILD FAILED')
            for line in job.log_lines:
                print('           ' + line)
            continue
        if job.status == 'CRASHED':
            code = 12
            status = 'ABEND  RC=0012'
        elif job.status == 'STOPPED':
            if code == 0:
                code = 4
            status = 'STOPPED BY OPERATOR  RC=0004'
        else:
            status = 'NORMAL END  RC=0000'
        print(job.name.upper().ljust(10) + ' ' + status.ljust(30) +
              ' EXECS ' + (format_number(job.stats.execs) if job.stats.execs else '-') +
              '  FT ' + str(job.stats.features or '-') +
              '  CORPUS ' + str(job.stats.corpus or '-'))
        if job.status == 'CRASHED' and job.artifact:
            print('           CRASH INPUT: ' + str(job.artifact))
    print('-' * REPORT_WIDTH)
    if code == 12:
        print('A FUZZER FOUND A CRASH. KEEP THE CRASH FILE AND TELL CLAUDE.')
    elif code == 0:
        print('NO CRASH FOUND. END OF JOB STREAM.')
    return code


def parse_args(argv):
    parser = argparse.ArgumentParser(
        description='Build the OverRosa fuzzers with clang and run them.')
    parser.add_argument('--minutes', type=int, default=None,
                        help='the time of the whole job stream (default: 30)')
    parser.add_argument('--target', choices=('all',) + ORDER, default=None,
                        help='the fuzzer to run (default: all)')
    parser.add_argument('--priority', choices=('idle', 'below', 'normal'), default=None,
                        help='the CPU priority of the fuzzer (default: below)')
    parser.add_argument('--memory', type=int, default=None,
                        help='the memory limit of the fuzzer in MB (default: 1024)')
    parser.add_argument('--config', default=None,
                        help='the settings file (default: overfuzz.ini in the repository root)')
    parser.add_argument('--rebuild', action='store_true',
                        help='build again although no source changed')
    parser.add_argument('--build-only', action='store_true',
                        help='build the targets and stop')
    parser.add_argument('--plain', action='store_true',
                        help='print the output of libFuzzer, with no screen')
    parser.add_argument('--no-intro', action='store_true',
                        help='start the jobs without the start screen')
    return parser.parse_args(argv)


def main(argv):
    global HISTORY
    args = parse_args(argv)
    options = configure(args)
    order = list(ORDER) if options.target == 'all' else [options.target]

    if options.build_only:
        code = 0
        for name in order:
            if build(name, options.rebuilt):
                print('BUILD OK   ' + name)
            else:
                print('BUILD FAIL ' + name)
                for line in tail(BUILD / ('fuzz_' + name) / 'build.log'):
                    print('  ' + line)
                code = 8
        return code

    interactive = sys.stdout.isatty() and not options.plain
    if not interactive and not options.plain:
        print('No terminal. Use --plain, or run the program in tmux.', file=sys.stderr)
        return 2
    if interactive:
        size = shutil.get_terminal_size((80, 24))
        if size.columns < MIN_COLUMNS or size.lines < MIN_ROWS:
            print(f'The window is too small. OverFuzz needs at least {MIN_COLUMNS} columns '
                  f'and {MIN_ROWS} rows.', file=sys.stderr)
            return 2

    seconds = max(60, int(options.minutes * 60 / len(order)))
    event('STREAM START')
    HISTORY = load_history()
    jobs = [Job(number, name, seconds) for number, name in enumerate(order, 1)]
    code = 0
    if interactive:
        terminal = Terminal()
        screen = Screen()
        terminal.enter()
        try:
            if not options.no_intro:
                size = terminal.size()
                show_boot(screen, terminal, frame_width(size.columns), size.lines)
            for job in jobs:
                try:
                    run_job(job, jobs, options, terminal, screen)
                except KeyboardInterrupt:
                    job.status = 'STOPPED'
                if job.status in ('FAILED', 'CRASHED', 'STOPPED'):
                    break
        finally:
            terminal.leave()
            screen.clear()
    else:
        try:
            for job in jobs:
                run_plain(job, options)
                if job.status in ('FAILED', 'CRASHED', 'STOPPED'):
                    break
        except KeyboardInterrupt:
            pass
    code = report(jobs)
    event('STREAM END RC=' + f'{code:04d}')
    return code


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
