#!/usr/bin/env python3
"""OverFuzz in a terminal: build the fuzzers of OverRosa with clang and run them.

The Windows console is tools/overfuzz.ps1. This program does the same jobs on Linux, with
the same targets, seeds and limits. It builds a fuzzer only when a source changed, runs it
at a low priority, and shows the numbers. The corpus stays in build/fuzz_<target>/corpus.
A crash leaves a file crash-* in build/fuzz_<target>.

A run of many hours needs a terminal that stays open. Start the program in tmux or screen
(see docs/vps.md).

Usage:
    python3 tools/overfuzz.py --minutes 30
    python3 tools/overfuzz.py --target wire --minutes 10
    python3 tools/overfuzz.py --minutes 480 --memory 2048
    python3 tools/overfuzz.py --build-only
    python3 tools/overfuzz.py --plain --minutes 480

Keys: Q stops the job and keeps the corpus. Ctrl+C does the same.

Requires: clang with libFuzzer and AddressSanitizer (sudo apt install clang), python3.
"""
import argparse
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

WIDTH = 78
MIN_COLUMNS = 79
MIN_ROWS = 24
REPO = Path(__file__).resolve().parent.parent
BUILD = REPO / 'build'
REPORT_WIDTH = 72

GREEN = '\x1b[32m'
DIM = '\x1b[2;32m'
ALERT = '\x1b[31m'
BRIGHT = '\x1b[97m'
RESET = '\x1b[0m'

PRIORITY_NICE = {'idle': 19, 'below': 10, 'normal': 0}

STATS_LINE = re.compile(
    r'^#(\d+)\s+(\w+)(?:\s+cov: (\d+))?\s+ft: (\d+) corp: (\d+)/(\S+)'
    r'(?:.*?exec/s: (\d+))?(?:.*?rss: (\d+)Mb)?'
)


class Target:
    """One fuzz target: its harness, its sources and the longest input."""

    def __init__(self, title, harness, sources, max_len=4096):
        self.title = title
        self.harness = harness
        self.sources = sources
        self.max_len = max_len


TARGETS = {
    'offer': Target('OFFER READER', 'fuzz_offer.c', (
        'src/common/name_rules.c', 'src/common/asset_slots.c', 'src/common/offer.c',
        'src/common/json_read.c')),
    'request': Target('REQUEST AND WIRE READERS', 'fuzz_request.c', (
        'src/host/host_request.c', 'src/common/json_read.c', 'src/common/wire.c')),
    'head': Target('HTTP HEAD READER', 'fuzz_head.c', ('src/host/host_head.c',)),
    'media': Target('MODEL, SOUND, PICTURE RULES', 'fuzz_media.c', (
        'src/common/media_check.c', 'src/common/map_check.c'), max_len=65536),
    'host': Target('HOST MODULE', 'fuzz_host.c', (
        'src/host/host.c', 'src/host/host_request.c', 'src/host/host_catalog.c',
        'src/host/host_offer.c', 'src/common/wire.c', 'src/common/offer.c',
        'src/common/json_read.c', 'src/common/sha256.c', 'src/common/asset_registry.c',
        'src/common/asset_slots.c', 'src/common/name_rules.c', 'src/common/mod_manifest.c',
        'src/common/media_check.c', 'src/common/map_check.c')),
    'wire': Target('GAME PACKET READERS', 'fuzz_wire.c', ('src/common/wire.c',)),
}

ORDER = ('offer', 'request', 'head', 'media', 'host', 'wire')


class Stats:
    """The numbers that the current fuzzer printed."""

    def __init__(self):
        self.execs = 0
        self.cov = 0
        self.features = 0
        self.corpus = 0
        self.rate = 0
        self.rss = 0
        self.last_new = 0.0


def format_time(seconds):
    seconds = max(0, int(seconds))
    return f'{seconds // 3600:02d}:{seconds % 3600 // 60:02d}:{seconds % 60:02d}'


def format_number(value):
    return f'{int(value):,}'


def rule():
    return f'{DIM}+{"-" * (WIDTH - 2)}+{RESET}'


def box(text, color=GREEN):
    text = str(text)[:WIDTH - 4]
    return f'{DIM}| {RESET}{color}{text.ljust(WIDTH - 4)}{RESET}{DIM} |{RESET}'


def box2(label1, value1, label2, value2, color=GREEN):
    left = (label1 + ' ').ljust(17, '.') + ' ' + str(value1).rjust(12)
    right = (label2 + ' ').ljust(17, '.') + ' ' + str(value2).rjust(12)
    text = left.ljust(36) + right.ljust(WIDTH - 4 - 36)
    return box(text, color)


def executable(name):
    return BUILD / ('fuzz_' + name) / ('fuzz_' + name)


def tail(path, count=12):
    try:
        lines = Path(path).read_text(errors='replace').splitlines()
    except OSError:
        return []
    return lines[-count:]


class Screen:
    """A fixed view in the terminal: each frame replaces the one before it."""

    def draw(self, lines):
        sys.stdout.write('\x1b[H' + '\n'.join(lines) + '\x1b[J')
        sys.stdout.flush()

    def clear(self):
        sys.stdout.write('\x1b[2J\x1b[H')
        sys.stdout.flush()


class Terminal:
    """The raw terminal: a hidden cursor and one key at a time."""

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


def frame(job, target, index, count, args, stats, elapsed, seconds, state, state_color,
          history, logs):
    width = WIDTH
    bar_width = width - 4 - 7
    fraction = min(1.0, elapsed / max(1, seconds))
    out = [rule()]
    stamp = time.strftime('%H:%M:%S')
    head = 'O V E R F U Z Z' + '  V1.0'.ljust(14) + 'OVERROSA SECURITY TEST FACILITY'
    out.append(box(head[:width - 4 - 14] + stamp.rjust(14)))
    out.append(box('JOB    : ' + job.ljust(25) + 'STATUS : ' + state, state_color))
    out.append(box('TARGET : ' + target.title + '   (JOB ' + str(index) + ' OF ' + str(count) + ')'))
    out.append(box('CLASS  : ' + args.priority.upper() + ' (BACKGROUND)   LIMIT ' + str(args.memory) + ' MB'))
    out.append(box('ELAPSED ' + format_time(elapsed) + '   OF ' + format_time(seconds) +
                   '   LEFT ' + format_time(seconds - elapsed)))
    filled = int(fraction * bar_width)
    out.append(box('[' + '#' * filled + '.' * (bar_width - filled) + '] ' +
                   f'{int(fraction * 100):3d}%'))
    out.append(rule())
    out.append(box2('EXECUTIONS', format_number(stats.execs), 'EXEC PER SEC', format_number(stats.rate)))
    out.append(box2('COVERAGE', format_number(stats.cov), 'FEATURES', format_number(stats.features)))
    out.append(box2('CORPUS FILES', format_number(stats.corpus), 'MEMORY MB', format_number(stats.rss)))
    out.append(box2('CRASHES', '1' if state.startswith('ABEND') else '0',
                    'SINCE NEW PATH',
                    format_time(elapsed - stats.last_new) if stats.last_new else '--:--:--',
                    ALERT if state.startswith('ABEND') else GREEN))
    out.append(rule())
    peak = max(1, max(history) if history else 1)
    spark = ''.join(' .:-=+*#%@'[int(value / peak * 9)] for value in history)
    out.append(box('THROUGHPUT ' + spark))
    out.append(rule())
    window = list(logs)[-6:]
    for _ in range(6 - len(window)):
        out.append(box('', DIM))
    for when, text in window:
        if text.startswith('***'):
            color = ALERT
        elif elapsed - when < 2.5:
            color = BRIGHT
        elif elapsed - when < 8:
            color = GREEN
        else:
            color = DIM
        out.append(box(text, color))
    out.append(rule())
    out.append(box('Q = STOP JOB AND KEEP CORPUS', DIM))
    out.append(rule())
    return out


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
    elif name == 'media':
        # Real files from the test client folder start the search. The first byte picks the rule.
        for kind, pattern, first in (('model', '*.csm', 0), ('sound', '*.wav', 1),
                                     ('texture', '*.png', 2)):
            source = BUILD / 'client_test' / kind
            if not source.is_dir():
                continue
            files = [p for p in sorted(source.glob(pattern))
                     if p.is_file() and p.stat().st_size < 60000][:40]
            for path in files:
                (corpus / ('seed_' + kind + '_' + path.name)).write_bytes(
                    bytes([first]) + path.read_bytes())
    elif name == 'wire':
        # One good packet of each type: a sound at a place, a sound to the player, a message.
        magic = bytes([0x37, 0x44, 0x46, 0x50])
        one = bytes([0, 0, 0x80, 0x3f])
        (corpus / 'seed_sound_at').write_bytes(
            magic + bytes([0x42, 47, 0]) + bytes(12) + one + one)
        (corpus / 'seed_sound_to').write_bytes(magic + bytes([0x43, 48, 0]) + one + one)
        (corpus / 'seed_widget').write_bytes(
            magic + bytes([0x44, 1, 0, 50, 0, 0, 0]) + b'Hello' + bytes(43))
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
    for folder in ('src/common', 'src/host'):
        files += list((REPO / folder).glob('*.h'))
    return any(f.stat().st_mtime > built for f in files if f.is_file())


def build(name, rebuild):
    """Build one fuzzer when a source changed. Return True on success."""
    folder = BUILD / ('fuzz_' + name)
    corpus = folder / 'corpus'
    corpus.mkdir(parents=True, exist_ok=True)
    if not needs_build(name, rebuild):
        return True
    clang = shutil.which('clang')
    if clang is None:
        print('clang is not installed. Run: sudo apt install clang', file=sys.stderr)
        return False
    command = [clang, '-g', '-O1', '-fsanitize=fuzzer,address', '-fno-omit-frame-pointer',
               '-I', 'src/common', '-I', 'src/host',
               'instrumentation/tests/' + TARGETS[name].harness]
    command += TARGETS[name].sources
    command += ['-o', str(executable(name).relative_to(REPO))]
    with open(folder / 'build.log', 'w') as log:
        result = subprocess.run(command, cwd=REPO, stdout=log, stderr=subprocess.STDOUT)
    return result.returncode == 0


def fuzzer_command(name, seconds, args):
    target = TARGETS[name]
    return [str(executable(name)), 'corpus',
            '-max_len=' + str(target.max_len),
            '-max_total_time=' + str(seconds),
            '-rss_limit_mb=' + str(args.memory),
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


def parse_line(line, stats, logs, last_logged, elapsed):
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
        if match.group(8):
            stats.rss = int(match.group(8))
        stamp = time.strftime('%H:%M:%S')
        text = None
        if kind == 'NEW':
            stats.last_new = elapsed
            text = stamp + ' NEW PATH FOUND    FEATURES=' + str(stats.features) + \
                   ' CORPUS=' + str(stats.corpus)
        elif kind == 'INITED':
            text = stamp + ' CORPUS LOADED     FILES=' + str(stats.corpus)
        elif kind == 'REDUCE':
            text = stamp + ' PATH SHORTENED    CORPUS=' + str(stats.corpus)
        if text and last_logged.get(kind) != stamp:
            last_logged[kind] = stamp
            logs.append((elapsed, text))
        return None
    if ('ERROR: AddressSanitizer' in line or 'ERROR: libFuzzer' in line
            or 'deadly signal' in line):
        crash = line.strip().upper()
        logs.append((elapsed, time.strftime('%H:%M:%S') + ' *** ' + crash[:50]))
        return crash
    if 'Test unit written to' in line:
        crash = 'CRASH FILE ' + line.split('Test unit written to', 1)[1].strip()
        logs.append((elapsed, time.strftime('%H:%M:%S') + ' *** CRASH INPUT SAVED'))
        return crash
    return None


def newest_artifact(folder, started):
    files = [path for path in folder.glob('crash-*')
             if path.is_file() and path.stat().st_mtime >= started - 1]
    return max(files, key=lambda path: path.stat().st_mtime) if files else None


def result(crashed=False, stopped=False, failed=False, execs='-', cov='-', corpus='-',
           artifact=None, log_lines=None):
    return {'crashed': crashed, 'stopped': stopped, 'failed': failed, 'execs': execs,
            'cov': cov, 'corpus': corpus, 'artifact': artifact,
            'log_lines': log_lines or []}


def run_plain(name, seconds, args):
    folder = BUILD / ('fuzz_' + name)
    (folder / 'corpus').mkdir(parents=True, exist_ok=True)
    add_seeds(name, folder)
    started = time.time()
    command = fuzzer_command(name, seconds, args)
    print('START ' + ' '.join(command))
    process = None
    try:
        process = subprocess.Popen(command, cwd=folder, env=fuzzer_environment(),
                                   preexec_fn=nice_call(args.priority), start_new_session=True)
        code = process.wait()
    except KeyboardInterrupt:
        if process is not None and process.poll() is None:
            process.send_signal(signal.SIGINT)
            try:
                process.wait(10)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
        return result(stopped=True)
    artifact = newest_artifact(folder, started)
    return result(crashed=(code == 77 or artifact is not None), artifact=artifact)


def run_with_screen(name, index, count, seconds, args, terminal, screen):
    target = TARGETS[name]
    folder = BUILD / ('fuzz_' + name)
    (folder / 'corpus').mkdir(parents=True, exist_ok=True)
    job = 'FUZZ-' + name.upper() + '-' + f'{index:02d}'
    stats = Stats()
    logs = deque(maxlen=200)
    history = deque(maxlen=WIDTH - 18)
    last_logged = {}
    crash = None

    if needs_build(name, args.rebuild):
        screen.draw([rule(), box('OVERFUZZ  JOB ' + job + '  ' + target.title),
                     box('COMPILING (A SOURCE CHANGED OR THERE IS NO PROGRAM YET. ABOUT HALF A MINUTE) ...',
                         DIM), rule()])
    if not build(name, args.rebuild):
        return result(failed=True, log_lines=tail(folder / 'build.log'))

    add_seeds(name, folder)
    started = time.time()
    output = open(folder / 'run.out', 'wb')
    process = subprocess.Popen(fuzzer_command(name, seconds, args), cwd=folder,
                               stdout=output, stderr=subprocess.PIPE,
                               env=fuzzer_environment(), preexec_fn=nice_call(args.priority),
                               start_new_session=True)
    messages = queue.Queue()
    reader = threading.Thread(target=read_lines, args=(process.stderr, messages), daemon=True)
    reader.start()

    def handle(line, elapsed):
        nonlocal crash
        found = parse_line(line, stats, logs, last_logged, elapsed)
        if found:
            crash = found

    clock = time.monotonic()
    start = clock
    next_sample = 0
    next_draw = 0
    tick = 0
    stopped = False
    elapsed = 0.0
    try:
        while True:
            now = time.monotonic()
            elapsed = now - start
            while True:
                try:
                    line = messages.get_nowait()
                except queue.Empty:
                    break
                handle(line, elapsed)
            if elapsed >= next_sample:
                history.append(stats.rate)
                next_sample = elapsed + 2
            exited = process.poll() is not None
            if crash:
                state, state_color = 'ABEND', ALERT
            elif exited:
                state, state_color = 'ENDED', GREEN
            else:
                state, state_color = 'RUNNING ' + '|/-\\'[tick % 4], GREEN
            if now >= next_draw:
                screen.draw(frame(job, target, index, count, args, stats, elapsed, seconds,
                                  state, state_color, history, logs))
                next_draw = now + 0.2
                tick += 1
            if exited:
                break
            if crash:
                time.sleep(0.5)
                break
            if terminal.key() in ('q', 'Q'):
                stopped = True
                break
            if elapsed > seconds + 120:
                stopped = True
                break
            time.sleep(0.05)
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

    artifact = newest_artifact(folder, started)
    crashed = crash is not None or artifact is not None
    return result(crashed=crashed, stopped=stopped, execs=format_number(stats.execs),
                  cov=format_number(stats.cov), corpus=format_number(stats.corpus),
                  artifact=artifact)


def report(results):
    print('')
    print('OVERFUZZ  JOB REPORT')
    print('-' * REPORT_WIDTH)
    code = 0
    for name, item in results:
        if item['failed']:
            code = 8
            print(name.upper().ljust(10) + ' BUILD FAILED')
            for line in item['log_lines']:
                print('           ' + line)
            continue
        if item['crashed']:
            code = 12
            status = 'ABEND  RC=0012'
        elif item['stopped']:
            if code == 0:
                code = 4
            status = 'STOPPED BY OPERATOR  RC=0004'
        else:
            status = 'NORMAL END  RC=0000'
        print(name.upper().ljust(10) + ' ' + status.ljust(30) +
              ' EXECS ' + str(item['execs']) + '  FT ' + str(item['cov']) +
              '  CORPUS ' + str(item['corpus']))
        if item['crashed'] and item['artifact']:
            print('           CRASH INPUT: ' + str(item['artifact']))
    print('-' * REPORT_WIDTH)
    if code == 12:
        print('A FUZZER FOUND A CRASH. KEEP THE CRASH FILE AND TELL CLAUDE.')
    elif code == 0:
        print('NO CRASH FOUND. END OF JOB STREAM.')
    return code


def parse_args(argv):
    parser = argparse.ArgumentParser(
        description='Build the OverRosa fuzzers with clang and run them.')
    parser.add_argument('--minutes', type=int, default=30,
                        help='the time of the whole job stream (default: 30)')
    parser.add_argument('--target', choices=('all',) + ORDER, default='all',
                        help='the fuzzer to run (default: all)')
    parser.add_argument('--priority', choices=('idle', 'below', 'normal'), default='below',
                        help='the CPU priority of the fuzzer (default: below)')
    parser.add_argument('--memory', type=int, default=1024,
                        help='the memory limit of the fuzzer in MB (default: 1024)')
    parser.add_argument('--rebuild', action='store_true',
                        help='build again although no source changed')
    parser.add_argument('--build-only', action='store_true',
                        help='build the targets and stop')
    parser.add_argument('--plain', action='store_true',
                        help='print the output of libFuzzer, with no screen')
    return parser.parse_args(argv)


def main(argv):
    args = parse_args(argv)
    order = list(ORDER) if args.target == 'all' else [args.target]

    if args.build_only:
        code = 0
        for name in order:
            if build(name, args.rebuild):
                print('BUILD OK   ' + name)
            else:
                print('BUILD FAIL ' + name)
                for line in tail(BUILD / ('fuzz_' + name) / 'build.log'):
                    print('  ' + line)
                code = 8
        return code

    interactive = sys.stdout.isatty() and not args.plain
    if not interactive and not args.plain:
        print('No terminal. Use --plain, or run the program in tmux.', file=sys.stderr)
        return 2
    if interactive:
        columns, rows = shutil.get_terminal_size((80, 24))
        if columns < MIN_COLUMNS or rows < MIN_ROWS:
            print(f'The window is too small. OverFuzz needs at least {MIN_COLUMNS} columns '
                  f'and {MIN_ROWS} rows.', file=sys.stderr)
            return 2

    seconds = max(60, int(args.minutes * 60 / len(order)))
    terminal = Terminal()
    screen = Screen() if interactive else None
    results = []
    if interactive:
        terminal.enter()
    try:
        for index, name in enumerate(order, 1):
            if screen is not None:
                screen.clear()
            try:
                if screen is not None:
                    item = run_with_screen(name, index, len(order), seconds, args, terminal, screen)
                else:
                    item = run_plain(name, seconds, args)
            except KeyboardInterrupt:
                item = result(stopped=True)
            results.append((name, item))
            if item['failed'] or item['crashed'] or item['stopped']:
                break
    finally:
        if interactive:
            terminal.leave()
            screen.clear()
    return report(results)


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
