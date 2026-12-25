"""Check two tests of docs/mod-design.md (section 7).

FIELDS: each field of the game records ItemType, BulletType and ObjectType has one line in
tools/ci/mod_fields.txt:

    ItemType.mass = item: mass          the type and the keys (with commas) that set the field
    ItemType.shape ! <reason>           why a mod has no key for the field

FIXED TYPES: the game code must not get more tests of a fixed type number of an item, a vehicle
or a bullet. tools/ci/fixed_types.txt holds the count of each file. A count can only go down.

The count is a search by line, not a C parser. It finds:
- a compare (== != < > <= >=) of a type expression with a number or with an ITEM_, OBJECT_,
  VEHICLE_ or BULLET_ constant,
- a "case" label in a "switch" on a type expression.
A type expression is "->type" or ".type" of a name in RECEIVERS, or a name in NAMES. A bare
"type" counts before a constant, and before a number only in the files of BARE_TYPE. The search
does not find a number on the left side, an index such as sr_itemtypes[12], or a test in a
function such as createitem(24).

Usage: python -I tools/ci/check_mod_design.py                  (exit code 1 when a check fails)
       python -I tools/ci/check_mod_design.py --update         write the lower counts
       python -I tools/ci/check_mod_design.py --update --allow-more
"""
import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
FIELDS = 'tools/ci/mod_fields.txt'
BASELINE = 'tools/ci/fixed_types.txt'

STRUCTS = {
    'ItemType': 'src/include/sr_types.h',
    'ObjectType': 'src/include/sr_types.h',
    'BulletType': 'src/include/sr_storage_types.h',
}

SCANNED = ('src/game', 'src/net', 'src/client', 'src/server')
RECEIVERS = {'item', 'it', 'gun', 'held', 'phone', 'parent', 'c', 'holder', 'other', 'caller', 'entry',
             'object', 'o', 'ob', 'obj', 'bullet', 'sr_items', 'sr_objects', 'sr_data_item', 'sr_data_object'}
# Short names that are an item, a vehicle or a bullet in one file only. Other files use them for bonds.
FILE_RECEIVERS = {'src/game/objects.c': {'a', 'b'}, 'src/game/bullet_sim.c': {'b'}}
NAMES = {'item_type', 'itemtype', 'object_type', 'vehicle_type', 'bullet_type', 'left_type', 'right_type'}
BARE_TYPE = {'src/game/' + n + '.c' for n in ('collide', 'human_arms', 'item_logic', 'items', 'logic', 'missions',
                                              'object_create', 'player', 'vehicle_types')}
# Lines where a bare "type" is another kind of thing.
NOT_A_TYPE = {'src/game/logic.c': ('type == 2 || type == 4', 'type == 5 && bank')}  # building types

OPERATOR = r'(==|!=|<=|>=|<(?![<=])|>(?![>=]))'
CONSTANT = r'(?:ITEM|OBJECT|VEHICLE|BULLET)_(?![A-Z0-9_]*(?:CAPACITY|BASE|COUNT|TYPES|MASK|BITS))[A-Z0-9_]+'
VALUE = r'(0x[0-9a-fA-F]+|\d+(?![\d.])|' + CONSTANT + r')'
EXPRESSION = r'(?<![\w.>])((?:([A-Za-z_]\w*)\s*(?:\[(?:[^\[\]]|\[[^\[\]]*\])*\])?\s*(?:->|\.)\s*)?([A-Za-z_]\w*))'
COMPARE = re.compile(EXPRESSION + r'\s*' + OPERATOR + r'\s*' + VALUE)
SWITCH = re.compile(r'\bswitch\s*\(\s*' + EXPRESSION + r'\s*\)\s*\{')
CASE = re.compile(r'\bcase\s+' + VALUE + r'\s*:')
TOKEN = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)


def read(path):
    return (ROOT / path).read_text(encoding='utf-8', errors='replace')


def strip(text, strings=False):
    """Remove the comments, and the strings when "strings" is true. The lines keep their numbers."""
    def blank(match):
        token = match.group(0)
        if token[0] != '/' and not strings:
            return token
        return ('""' if token[0] != '/' else ' ') + '\n' * token.count('\n')
    return TOKEN.sub(blank, text)


def struct_fields(text, name):
    text = strip(text)
    match = re.search(r'typedef\s+union\s+%s\s*\{\s*struct\s*\{(.*?)\}\s*;\s*uint8_t\s+lf_raw' % name, text, re.S)
    if not match:
        match = re.search(r'typedef\s+struct\s+%s\s*\{([^{}]*)\}\s*%s\s*;' % (name, name), text)
    if not match:
        return None
    fields = []
    for declaration in re.sub(r'^\s*#.*$', '', match.group(1), flags=re.M).split(';'):
        for part in declaration.split(','):
            found = re.search(r'([A-Za-z_]\w*)\s*(?:\[[^\]]*\]\s*)*$', part.strip())
            if found:
                fields.append(found.group(1))
    return fields


def key_rows(sources):
    """Return the keys of each type of a mod: {"item": {"mass", ...}}. "sources" are the texts of src/common."""
    sources = [strip(text) for text in sources]
    arrays = {}
    for number, text in enumerate(sources):
        for name, body in re.findall(r'\bModKey\s+(\w+)\s*\[[^\]]*\]\s*=\s*\{(.*?)\n\};', text, re.S):
            keys = set(re.findall(r'(?:\{|\bSHAPE\()\s*"([^"]+)"', body))
            arrays[(number, name)] = keys
            if name.startswith('mod_part_'):
                arrays[name] = keys
    types = {}
    for number, text in enumerate(sources):
        groups = {name: body for name, body in re.findall(r'\bModKeyGroup\s+(\w+)\[\]\s*=\s*\{(.*?)\};', text, re.S)}
        for kind, group in re.findall(r'\bModType\s+mod_type_\w+\s*=\s*\{\s*\.name\s*=\s*"(\w+)".*?\.groups\s*=\s*(\w+)', text, re.S):
            keys = types.setdefault(kind, set())
            for array in re.findall(r'MOD_(?:OWN|PART)\(\s*(\w+)', groups.get(group, '')):
                keys |= arrays.get((number, array), arrays.get(array, set()))
    return types


def check_fields(structs, listing, types):
    """"structs" is {name: [field]}, "listing" the text of mod_fields.txt, "types" the result of key_rows."""
    errors = []
    seen = set()
    for number, line in enumerate(listing.splitlines(), 1):
        line = line.strip()
        if not line or line.startswith('#'):
            continue
        match = re.match(r'(\w+)\.(\w+)\s*(=|!)\s*(.*)$', line)
        if not match:
            errors.append(f'{FIELDS}:{number}: bad line, expected "Type.field = type: key" or "Type.field ! reason"')
            continue
        struct, field, sign, rest = match.groups()
        entry = f'{struct}.{field}'
        if entry in seen:
            errors.append(f'{FIELDS}:{number}: {entry}: duplicate entry')
        seen.add(entry)
        if field not in structs.get(struct, []):
            errors.append(f'{FIELDS}:{number}: {entry}: field not found')
        if sign == '!':
            if not rest:
                errors.append(f'{FIELDS}:{number}: {entry}: empty reason')
            continue
        kind, colon, keys = rest.partition(':')
        if not colon or not keys.strip():
            errors.append(f'{FIELDS}:{number}: {entry}: expected "type: key"')
            continue
        for key in (k.strip() for k in keys.split(',')):
            if key not in types.get(kind.strip(), ()):
                errors.append(f'{FIELDS}:{number}: {entry}: key "{key}" of type "{kind.strip()}" not found')
    for struct, fields in structs.items():
        for field in fields:
            if f'{struct}.{field}' not in seen:
                errors.append(f'{struct}.{field}: no key and no reason in {FIELDS}')
    return errors


def is_type(path, receiver, name, bare_ok):
    if receiver is not None:
        return name == 'type' and receiver in RECEIVERS | FILE_RECEIVERS.get(path, set())
    return name in NAMES or (name == 'type' and bare_ok)


def fixed_tests(path, text):
    """Return the line numbers of the tests of a fixed type, one for each test."""
    text = strip(text, strings=True)
    lines = text.split('\n')
    found = []
    for number, line in enumerate(lines, 1):
        if any(part in line for part in NOT_A_TYPE.get(path, ())):
            continue
        for match in COMPARE.finditer(line):
            receiver, name, operator, value = match.group(2, 3, 4, 5)
            if value == '0' and operator in ('<', '>='):
                continue  # a range check of an index
            if is_type(path, receiver, name, path in BARE_TYPE or not value[0].isdigit()):
                found.append(number)
    for match in SWITCH.finditer(text):
        if not is_type(path, match.group(2), match.group(3), path in BARE_TYPE):
            continue
        depth, end = 1, match.end()
        while end < len(text) and depth:
            depth += {'{': 1, '}': -1}.get(text[end], 0)
            end += 1
        for case in CASE.finditer(text, match.end(), end):
            found.append(text.count('\n', 0, case.start()) + 1)
    return sorted(found)


def scanned_files():
    command = ['git', 'ls-files', '--cached', '--others', '--exclude-standard', '--', *SCANNED]
    names = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, check=True).stdout.split('\n')
    return sorted({n for n in names if n.endswith(('.c', '.h', '.inc')) and (ROOT / n).is_file()})


def read_baseline():
    path = ROOT / BASELINE
    if not path.is_file():
        return None
    counts = {}
    for line in path.read_text(encoding='utf-8').splitlines():
        if line.strip() and not line.startswith('#'):
            name, count = line.rsplit(None, 1)
            counts[name] = int(count)
    return counts


def write_baseline(found):
    text = '# Tests of a fixed type in each file. Written by tools/ci/check_mod_design.py --update.\n'
    text += ''.join(f'{name} {len(lines)}\n' for name, lines in sorted(found.items()))
    (ROOT / BASELINE).write_text(text, encoding='utf-8', newline='\n')


def check_fixed(found, baseline):
    """"found" is {file: [line]}, "baseline" {file: count}. Return the files with more and with fewer tests."""
    more, fewer = [], []
    for name in sorted(set(found) | set(baseline)):
        lines, limit = found.get(name, []), baseline.get(name, 0)
        if len(lines) > limit:
            where = ', '.join(str(n) for n in sorted(set(lines)))
            more.append(f'{name}: {len(lines)} tests of a fixed type, baseline {limit}, lines {where}')
        elif len(lines) < limit:
            fewer.append(f'{name}: {len(lines)} tests of a fixed type, baseline {limit}, run with --update')
    return more, fewer


def main():
    parser = argparse.ArgumentParser(description='Check the fields of the game records and the tests of a fixed type.')
    parser.add_argument('--update', action='store_true', help='write the baseline of the fixed types')
    parser.add_argument('--allow-more', action='store_true', help='with --update: let a count go up')
    args = parser.parse_args()

    errors = []
    structs = {}
    for name, path in STRUCTS.items():
        fields = struct_fields(read(path), name)
        if not fields:
            errors.append(f'{path}: struct {name} not found')
        structs[name] = fields or []
    types = key_rows(p.read_text(encoding='utf-8', errors='replace') for p in sorted((ROOT / 'src/common').glob('*.c')))
    listing = read(FIELDS) if (ROOT / FIELDS).is_file() else ''
    errors += check_fields(structs, listing, types)

    found = {name: lines for name in scanned_files() if (lines := fixed_tests(name, read(name)))}
    baseline = read_baseline()
    if args.update:
        more = check_fixed(found, baseline)[0] if baseline is not None else []
        if more and not args.allow_more:
            errors += more + [f'{BASELINE}: not written, a count went up (--allow-more accepts it)']
        else:
            write_baseline(found)
    elif baseline is None:
        errors.append(f'{BASELINE}: file not found, run with --update')
    else:
        more, fewer = check_fixed(found, baseline)
        errors += more + fewer

    for error in errors:
        print(error)
    print(f'{sum(map(len, structs.values()))} fields, {sum(map(len, found.values()))} tests of a fixed type '
          f'in {len(found)} files, {len(errors)} problem(s)')
    sys.exit(1 if errors else 0)


if __name__ == '__main__':
    main()
