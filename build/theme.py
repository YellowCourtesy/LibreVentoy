#!/usr/bin/env python3
"""Make the pictures of the boot menu theme. Needs Pillow and the DejaVu fonts.

Usage: theme.py     Run it by hand after a change here and commit the result.

It writes the parts of the boxes and the name above the menu to
INSTALL/grub/themes/ventoy, and copies the whole theme to the example that users
can change, INSTALL/plugin/ventoy/theme. There is no background picture:
theme.txt sets one colour for it.
"""
import glob
import os
import shutil

from PIL import Image, ImageDraw, ImageFont

# From palette.json, "mocha", in https://github.com/catppuccin/palette
MAUVE, SURFACE1, SURFACE0, MANTLE = '#cba6f7', '#45475a', '#313244', '#181825'
SCALE = 8  # Corners are drawn larger and then made smaller, which smooths them.

os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'INSTALL'))
THEME, EXAMPLE = 'grub/themes/ventoy/', 'plugin/ventoy/theme/'


def box(name, radius, fill, line=None, x=(12, 4), y=(12, 4)):
    """Draw a box with round corners and cut it into the parts GRUB asks for.

    x and y are the size of an edge and of the middle. Without an edge there
    are no parts for it, and GRUB then adds no space around the content.
    """
    size = 2 * x[0] + x[1], 2 * y[0] + y[1]
    big = Image.new('RGBA', (size[0] * SCALE, size[1] * SCALE), fill + '00')
    ImageDraw.Draw(big).rounded_rectangle((0, 0, big.width - 1, big.height - 1), radius * SCALE,
                                          fill, line, SCALE if line else 0)
    picture = big.resize(size, Image.Resampling.BOX)
    for row, top, bottom in ('n', 0, y[0]), ('', y[0], y[0] + y[1]), ('s', y[0] + y[1], size[1]):
        for column, left, right in ('w', 0, x[0]), ('', x[0], x[0] + x[1]), ('e', x[0] + x[1], size[0]):
            if left < right and top < bottom:
                picture.crop((left, top, right, bottom)).save(f'{THEME}{name}_{row + column or "c"}.png')


for old in glob.glob(THEME + '*.png') + glob.glob(EXAMPLE + '*.png'):
    os.remove(old)
box('menu', 10, MANTLE, SURFACE0)
box('terminal_box', 10, '#000000', SURFACE0, (16, 4), (16, 4))  # GRUB's text background is black
box('select', 6, SURFACE1, None, (6, 4), (0, 30))  # 30 is item_height in theme.txt
box('slider', 5, MAUVE, None, (0, 10), (5, 4))  # 10 is scrollbar_width

font = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 56)
left, top, right, bottom = font.getbbox('LibreVentoy')
# theme.txt centres it with half of this width.
name = Image.new('RGBA', (400, 72), MAUVE + '00')
ImageDraw.Draw(name).text(((400 - right - left) / 2, (72 - bottom - top) / 2), 'LibreVentoy', MAUVE, font)
name.save(THEME + 'name.png')

for file in glob.glob(THEME + '*'):
    shutil.copy(file, EXAMPLE)
