"""Make the faces of the moon for the night sky: src/client/render/moon_table.c.

The source is the color map of the CGI Moon Kit of NASA (https://science.nasa.gov/svs/cgi-moon-kit, Ernie Wright and Noah Petro), file
lroc_color_poles_1k.jpg. NASA textures have no copyright, and NASA asks for the credit. Each face of the ball gets the mean light of its part of the map.

Usage: python -P tools/moon_table.py lroc_color_poles_1k.jpg
"""
import sys
from pathlib import Path

from PIL import Image

AROUND, HIGH = 72, 44
DARK, BRIGHT = 75, 180  # the light of the map in the seas and in the high lands
SEA_LIGHT = 0.38        # what a sea gets in the game
OUT = Path(__file__).resolve().parent.parent / 'src' / 'client' / 'render' / 'moon_table.c'


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    image = Image.open(sys.argv[1], formats=['JPEG']).convert('L')
    if image.size != (1024, 512):
        sys.exit(f'the map has {image.size} points, not 1024 x 512')
    # The middle of the map is the middle of the side that the Earth sees. Column 0 of the table is its east edge.
    small = image.crop((256, 0, 768, 512)).resize((AROUND // 2, HIGH), Image.Resampling.BOX).transpose(Image.Transpose.FLIP_LEFT_RIGHT)
    lines = ['/* The faces of the moon. tools/moon_table.py makes this file from a map of NASA (CGI Moon Kit). Do not edit it. */', '#include "render/moon_table.h"', '',
             'const uint8_t moon_faces[MOON_HIGH][MOON_AROUND / 2] = {']
    for y in range(HIGH):
        row = []
        for x in range(AROUND // 2):
            part = (small.getpixel((x, y)) - DARK) / (BRIGHT - DARK)
            row.append(round(255 * min(max(SEA_LIGHT + (1 - SEA_LIGHT) * part, 0.25), 1.0)))
        lines.append('    {' + ', '.join(map(str, row)) + '},')
    OUT.write_text('\n'.join(lines + ['};', '']), encoding='utf-8', newline='\n')
    print(f'{OUT.name}: {HIGH * AROUND // 2} faces')


if __name__ == '__main__':
    main()
