#!/usr/bin/env python3
"""Start a disk image in QEMU, press keys and take pictures.

Usage: boot.py IMAGE bios|uefi|secureboot|arm64 OUTPUT_FOLDER STEP...

A step is SECONDS:KEYS. It waits that long, takes a picture and then presses
the keys, which are separated by commas and named as in QEMU's sendkey. "-"
presses nothing. For example "20:down,ret". The image is not changed.
"""
import json
import os
import shutil
import socket
import subprocess
import sys
import time

image, firmware, out, steps = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4:]
os.makedirs(out, exist_ok=True)
sock = os.path.join(out, 'qmp')
arm = firmware == 'arm64'
kvm = not arm and os.access('/dev/kvm', os.W_OK)
if arm:
    # Files of Ubuntu's qemu-efi-aarch64 package, without Secure Boot.
    code, variables = '/usr/share/AAVMF/AAVMF_CODE.no-secboot.fd', '/usr/share/AAVMF/AAVMF_VARS.fd'
    cmd = ['qemu-system-aarch64', '-M', 'virt', '-cpu', 'cortex-a57', '-accel', 'tcg', '-device', 'ramfb']
else:
    # Files of Ubuntu's ovmf package, without Secure Boot.
    code, variables = '/usr/share/OVMF/OVMF_CODE_4M.fd', '/usr/share/OVMF/OVMF_VARS_4M.fd'
    machine = 'q35'
    if firmware == 'secureboot':
        # With Secure Boot on and Microsoft's certificates.
        code, variables = '/usr/share/OVMF/OVMF_CODE_4M.ms.fd', '/usr/share/OVMF/OVMF_VARS_4M.ms.fd'
        machine = 'q35,smm=on'
    # Five-level paging is off because few real computers have it.
    cmd = ['qemu-system-x86_64', '-M', machine, '-accel', 'kvm' if kvm else 'tcg',
           '-cpu', 'host' if kvm else 'max,la57=off',
           # QEMU's standard card gives distorted pictures of Windows on UEFI.
           '-vga', 'std' if firmware == 'bios' else 'virtio']
cmd += ['-m', '4096', '-smp', '2', '-nic', 'none', '-display', 'none',
        '-drive', f'file={image},format=raw,if=none,id=stick,snapshot=on',
        '-device', 'qemu-xhci', '-device', 'usb-storage,drive=stick', '-device', 'usb-kbd',
        '-serial', f'file:{out}/serial.txt', '-qmp', f'unix:{sock},server,wait=off']
if firmware == 'secureboot':
    cmd += ['-global', 'driver=cfi.pflash01,property=secure,value=on', '-global', 'ICH9-LPC.disable_s3=1']
if firmware != 'bios':
    shutil.copy(variables, f'{out}/vars.fd')
    cmd += ['-drive', f'if=pflash,format=raw,readonly=on,file={code}',
            '-drive', f'if=pflash,format=raw,file={out}/vars.fd']
qemu = subprocess.Popen(cmd)
try:
    s = socket.socket(socket.AF_UNIX)
    for _ in range(50):
        try:
            s.connect(sock)
            break
        except OSError:
            time.sleep(0.2)
    f = s.makefile('rw')

    def call(name, **args):
        f.write(json.dumps({'execute': name, 'arguments': args}) + '\n')
        f.flush()
        while True:
            answer = json.loads(f.readline())
            if 'error' in answer:
                raise RuntimeError(answer['error'])
            if 'return' in answer:
                return

    f.readline()
    call('qmp_capabilities')
    for i, step in enumerate(steps):
        wait, keys = step.split(':')
        time.sleep(float(wait))
        call('screendump', filename=os.path.abspath(f'{out}/{i:02}.png'), format='png')
        for key in [] if keys == '-' else keys.split(','):
            call('send-key', keys=[{'type': 'qcode', 'data': k} for k in key.split('-')])
            time.sleep(0.3)
finally:
    qemu.kill()
    qemu.wait()
    for name in ('qmp', 'vars.fd'):
        if os.path.exists(f'{out}/{name}'):
            os.remove(f'{out}/{name}')
