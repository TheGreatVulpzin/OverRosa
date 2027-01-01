"""Make the table of the real stars for the night sky: src/client/render/star_table.c.

The source is Wikidata, which is free for all uses (CC0): each star of the Bright Star Catalogue with its place, its magnitude in some bands and its
spectral type. The table keeps the stars up to magnitude 6.5, from the strongest to the weakest.

A star with no visual magnitude gets an estimate from another band. The color index (B-V) comes from the spectral type.

Usage: python -I tools/star_table.py --download FOLDER    (get the two lists, about 1 MB)
       python -I tools/star_table.py --write FOLDER       (make the table from the two lists)
"""
import argparse
import csv
import math
import re
import sys
import urllib.parse
import urllib.request
from collections import defaultdict
from pathlib import Path

OUT = Path(__file__).resolve().parent.parent / 'src' / 'client' / 'render' / 'star_table.c'
FAINTEST = 6.5
CATALOGUE = '?c pq:P972 wd:Q499138 ; ps:P528 ?code . ?s p:P528 ?c .'
QUERIES = {
    'place': f'SELECT ?code (SAMPLE(?r) AS ?ra) (SAMPLE(?d) AS ?dec) (SAMPLE(?t) AS ?type) WHERE {{ {CATALOGUE} '
             '?s wdt:P6257 ?r ; wdt:P6258 ?d . OPTIONAL { ?s wdt:P215 ?t } } GROUP BY ?code',
    'light': f'SELECT ?code ?band (MIN(?m) AS ?mag) WHERE {{ {CATALOGUE} ?s p:P1215 ?st . ?st ps:P1215 ?m ; pq:P1227 ?b . '
             '?b rdfs:label ?band FILTER(LANG(?band)="en") } GROUP BY ?code ?band',
}
# The color index and the difference between the visual and the K band for the main types. The values between are a mix.
TYPES = [('O', 5, -0.33, -0.9), ('B', 0, -0.30, -0.8), ('B', 5, -0.17, -0.4), ('A', 0, 0.0, 0.0), ('A', 5, 0.15, 0.4), ('F', 0, 0.30, 0.8), ('F', 5, 0.44, 1.1),
         ('G', 0, 0.60, 1.5), ('G', 5, 0.80, 1.9), ('K', 0, 1.00, 2.3), ('K', 5, 1.50, 3.6), ('M', 0, 1.56, 3.8), ('M', 5, 1.63, 5.9), ('M', 9, 1.70, 8.0)]
OTHER_TYPES = {'C': (2.0, 6.0), 'S': (1.8, 6.0), 'W': (-0.25, -0.6), 'N': (2.0, 6.0), 'R': (1.3, 3.0)}
# Wikidata has the light of a star that exploded in 1572 (HR 92). The two parts of Acrux have one entry with the light of one of them.
NOT_NOW = {'HR 92'}
FIXES = {'HR 4730': 0.77}


def download(folder):
    folder.mkdir(parents=True, exist_ok=True)
    for name, query in QUERIES.items():
        request = urllib.request.Request('https://query.wikidata.org/sparql?' + urllib.parse.urlencode({'query': query}),
                                         headers={'Accept': 'text/csv', 'User-Agent': 'star-list-script/1.0'})
        with urllib.request.urlopen(request, timeout=100) as answer:
            data = answer.read(8 << 20)
        (folder / f'{name}.csv').write_bytes(data)
        print(f'{name}: {len(data)} bytes')


def type_values(text):
    """The color index and V-K of a spectral type such as K2IIIp."""
    found = re.search(r'([OBAFGKM])\s*([0-9.]*)', text)
    if text[:1] in OTHER_TYPES:
        return OTHER_TYPES[text[0]]
    if not found:
        return 0.5, 1.2
    place = 'OBAFGKM'.index(found[1]) * 10 + min(float(found[2].strip('.') or 5), 9.5)
    rows = [('OBAFGKM'.index(t) * 10 + n, color, k) for t, n, color, k in TYPES]
    if place <= rows[0][0]:
        return rows[0][1:]
    for a, b in zip(rows, rows[1:]):
        if place <= b[0]:
            part = (place - a[0]) / (b[0] - a[0])
            return a[1] + (b[1] - a[1]) * part, a[2] + (b[2] - a[2]) * part
    return rows[-1][1:]


def visual(code, bands, color, v_minus_k):
    if code in FIXES:
        return FIXES[code]
    if 'V band' in bands:
        return bands['V band']
    if 'G band' in bands:
        return bands['G band'] + 0.02 + 0.2 * max(color, 0.0) ** 2
    if 'K band' in bands:
        return bands['K band'] + v_minus_k
    return None


def read(folder):
    bands = defaultdict(dict)
    with open(folder / 'light.csv', encoding='utf-8') as f:
        for row in csv.DictReader(f):
            bands[row['code']][row['band']] = float(row['mag'])
    stars = {}
    with open(folder / 'place.csv', encoding='utf-8') as f:
        for row in csv.DictReader(f):
            code, ra, dec = row['code'], float(row['ra']), float(row['dec'])
            if not re.fullmatch(r'HR \d+', code) or code in NOT_NOW or not (0 <= ra < 360 and -90 <= dec <= 90):
                continue
            color, v_minus_k = type_values(row['type'])
            light = visual(code, bands[code], color, v_minus_k)
            if light is not None and math.isfinite(light) and -2 < light <= FAINTEST:
                stars[code] = (light, ra, dec, color)
    return sorted(stars.values())


def write(folder):
    stars = read(folder)
    if len(stars) < 7000:
        sys.exit(f'only {len(stars)} stars: the lists are not complete')
    rows = [f'{{{round(ra / 360 * 65536) % 65536},{round(dec / 90 * 32767)},{round(light * 100)},{round(color * 100)}}}' for light, ra, dec, color in stars]
    lines = ['/* The stars that the eye can see. tools/star_table.py makes this file from Wikidata (CC0). Do not edit it. */', '#include "render/star_table.h"', '',
             f'const int star_count = {len(rows)};', '', 'const Star stars[] = {']
    lines += ['    ' + ', '.join(rows[i:i + 7]) + ',' for i in range(0, len(rows), 7)]
    OUT.write_text('\n'.join(lines + ['};', '']), encoding='utf-8', newline='\n')
    print(f'{len(rows)} stars, {OUT.stat().st_size} bytes')


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    action = parser.add_mutually_exclusive_group(required=True)
    action.add_argument('--download', type=Path, metavar='FOLDER')
    action.add_argument('--write', type=Path, metavar='FOLDER')
    args = parser.parse_args()
    if args.download:
        download(args.download)
    else:
        write(args.write)


if __name__ == '__main__':
    main()
