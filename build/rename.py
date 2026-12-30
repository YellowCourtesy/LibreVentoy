#!/usr/bin/env python3
"""Change the name that people see from Ventoy to LibreVentoy.

Usage: rename.py [FOLDER]     FOLDER is this repository, or a copy of Ventoy's.

Run it again after taking over a new version of Ventoy. Text that already has the
new name stays as it is. It changes texts in menus, windows, messages and web
pages, the names of the programs, and the label of the first partition.

These stay, because ISOs, existing USB sticks and other programs look for them:
names in code, folders and files named "ventoy" in lower case (ventoy.json,
ventoy.dat), the disk identifier, the GPT partition name, and /dev/mapper names.
Copyright notices and links to Ventoy's documentation stay as well.
"""
import glob
import os
import re
import sys

REPO = 'github.com/YellowCourtesy/LibreVentoy'
G = 'GRUB2/MOD_SRC/grub-2.04/grub-core/'
E = 'EDK2/edk2_mod/edk2-edk2-stable201911/MdeModulePkg/Application/'

# Only texts in quotation marks are changed in these.
CODE = [
    'Ventoy2Disk/Ventoy2Disk/*.c', 'Ventoy2Disk/Ventoy2Disk/*.h', 'LinuxGUI/Ventoy2Disk/*.c',
    'LinuxGUI/Ventoy2Disk/Core/*.[ch]', 'LinuxGUI/Ventoy2Disk/GTK/*.[ch]', 'LinuxGUI/Ventoy2Disk/Web/*.[ch]',
    'LinuxGUI/Ventoy2Disk/QT/*.cpp', 'LinuxGUI/Ventoy2Disk/QT/*.[ch]', 'LinuxGUI/Ventoy2Disk/Include/*.h',
    'Plugson/src/*.[ch]', 'Plugson/src/Core/*.[ch]', 'Plugson/src/Web/*.[ch]', 'Vlnk/src/*.[ch]',
    'vtoyjump/vtoyjump/*.[ch]', 'vtoycli/*.[ch]', G + 'ventoy/ventoy*.[ch]', G + 'normal/menu_text.c',
    G + 'gfxmenu/theme_loader.c', E + 'VtoyShim/*.c', E + 'Ventoy/*.c',
]
# The whole text is changed in these, except comments in scripts.
TEXT = [
    'Ventoy2Disk/Ventoy2Disk/*.rc', 'Plugson/vs/VentoyPlugson/VentoyPlugson/*.rc', 'Vlnk/vs/VentoyVlnk/VentoyVlnk/*.rc',
    'LinuxGUI/Ventoy2Disk/QT/*.ui', 'LinuxGUI/WebUI/*.html', 'Plugson/www/*.html', 'Plugson/www/static/js/vtoy.js', 'INSTALL/*.sh', 'INSTALL/README',
    'INSTALL/FOR_X64_ARM.txt', 'INSTALL/tool/*.sh', 'INSTALL/tool/VentoyGTK.glade', 'INSTALL/grub/*.cfg',
    'INSTALL/plugin/ventoy/ventoy_grub.cfg', 'Vlnk/VentoyVlnk.sh',
    'IMG/cpio/ventoy/loop/recalbox/ventoy-share.sh',
]
# Translations, where other languages add endings to the name.
LANGUAGES = ['LANGUAGES/languages.json', 'INSTALL/grub/menu/*.json', 'INSTALL/grub/help/*.txt']

# ventoy_pack.sh is Ventoy's own packaging script, kept for reference. The
# donation page is about Ventoy's author. The Visual Studio folders and the
# files that Qt generates are not used for the names.
SKIP_FILE = re.compile(r'INSTALL/ventoy_pack\.sh$|/plugson_donation\.html$')
SKIP_LINE = re.compile(
    r'Copyright|FF_VOLUME_STRS'
    r'|PrivateProfile|"\[Ventoy\]'                 # section name in the settings file
    r'|Table\[0\]\.Name|ventoy_fill_gpt_partname'  # GPT partition name
    r'|mkpart Ventoy|A fork of Ventoy'
    # The installers tell a stick with the original Ventoy from one with LibreVentoy.
    r'|has the original one|"Ventoy"\) == 0|\(\) == "Ventoy"|name === \'Ventoy\'|title\.replace\("LibreVentoy"')

PROGRAM = re.compile(r'(?<!Libre)(?<![A-Za-z0-9])Ventoy(2Disk|Plugson|Vlnk|GUI|Web|Worker|GTK)(?![A-Za-z0-9])')
NAME = re.compile(r'(?<!Libre)(?:(?<![A-Za-z0-9_])|(?<=\\[nrt]))Ventoy(?![A-Za-z0-9])')
NAME_ANY_ENDING = re.compile(r'(?<!Libre)(?:(?<![A-Za-z0-9_])|(?<=\\[nrt]))Ventoy')
STRING = re.compile(r'"(?:[^"\\\n]|\\.)*"')

# Exact changes: file, old, new. The script stops if there is neither.
EXACT = [
    # The bottom line of the menu shows the disk identifier, which is this address.
    (G + 'ventoy/ventoy_cmd.c', 'grub_memcpy(guidstr, &guid, sizeof(guid));',
     '(void)guid;\n    grub_snprintf(guidstr, sizeof(guidstr), "  LibreVentoy");'),
    (G + 'ventoy/ventoy_cmd.c', 'https://www.ventoy.net to use', f'https://{REPO} to use'),
    (E + 'Ventoy/Ventoy.c', 'official instructions in https://www.ventoy.net', f'instructions in https://{REPO}'),
    ('Ventoy2Disk/Ventoy2Disk/ff14/source/ff.c', 'buf[1] = 6; //label length', 'buf[1] = 11; //label length'),
    ('Ventoy2Disk/Ventoy2Disk/ff14/source/ff.c', 'memcpy(buf + 2, L"Ventoy", 2 * buf[1]);',
     'memcpy(buf + 2, L"LibreVentoy", 2 * buf[1]);'),
    ('LinuxGUI/Ventoy2Disk/Lib/exfat/src/mkfs/mkexfat_main.c', 'spc_bits, "Ventoy", volume', 'spc_bits, "LibreVentoy", volume'),
    ('Ventoy2Disk/Ventoy2Disk/WinDialog.c', 'L"https://www.ventoy.net", NULL', f'L"https://{REPO}", NULL'),
    ('Ventoy2Disk/Ventoy2Disk/Ventoy2Disk.rc', '<a>www.ventoy.net</a>', '<a>LibreVentoy</a>'),
    ('Ventoy2Disk/Ventoy2Disk/Ventoy2Disk.rc', '"Comments", "https://www.ventoy.net"', f'"Comments", "https://{REPO}"'),
]


def rename(text, name=NAME):
    return name.sub('LibreVentoy', PROGRAM.sub(r'LibreVentoy\1', text))


def change_line(line, kind, script):
    if SKIP_LINE.search(line):
        return line
    if kind == 'code':
        if re.match(r'\s*#\s*(include|pragma)', line):
            return line
        return STRING.sub(lambda m: rename(m[0]), line)
    if kind == 'text' and script and line.lstrip().startswith('#'):
        return line
    if 'VTOY_TEXT_MENU_VER="' in line:
        line = line.replace('  www.ventoy.net"', '"')
    return rename(line, NAME_ANY_ENDING if kind == 'languages' else NAME)


def read(path):
    data = open(path, 'rb').read()
    for start, coding in ((b'\xff\xfe', 'utf-16-le'), (b'\xef\xbb\xbf', 'utf-8')):
        if data.startswith(start):
            return data.decode(coding), coding
    try:
        return data.decode('utf-8'), 'utf-8'
    except UnicodeDecodeError:
        return data.decode('latin-1'), 'latin-1'


def main():
    os.chdir(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
    changed = 0
    for path, old, new in EXACT:
        text, coding = read(path)
        crlf = '\r\n' in text
        if crlf:
            new = new.replace('\n', '\r\n')
        if new not in text:
            if text.count(old) != 1:
                sys.exit(f'{path}: expected once, but found {text.count(old)} times: {old}')
            open(path, 'wb').write(text.replace(old, new).encode(coding))
            changed += 1
    for kind, patterns in (('code', CODE), ('text', TEXT), ('languages', LANGUAGES)):
        for pattern in patterns:
            files = sorted(glob.glob(pattern))
            if not files:
                sys.exit(f'no file fits {pattern}. Has Ventoy moved it?')
            for path in files:
                if SKIP_FILE.search(path):
                    continue
                text, coding = read(path)
                script = path.endswith(('.sh', '.cfg'))
                new = ''.join(change_line(x, kind, script) for x in text.splitlines(keepends=True))
                if new != text:
                    open(path, 'wb').write(new.encode(coding))
                    changed += 1
    print(f'{changed} changes of files')


main()
