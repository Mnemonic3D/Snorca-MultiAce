"""Resolve the active root filesystem using independent kernel and mounted block identities."""
import os
from pathlib import Path
import re
import stat

LIMIT = 2 * 1024 * 1024


def slot_text(path, limit=LIMIT):
    with open(path, 'rb') as f:
        data = f.read(limit + 1)
    if len(data) > limit:
        raise ValueError("Evidence exceeds the read limit")
    return data.decode('utf-8', 'replace')


def running_slot(cmdline, mounts, uevent, partition_device=None):
    tokens = cmdline.split()
    slots = [item.split('=', 1)[1] for item in tokens
             if item.startswith(('androidboot.slot_suffix=', 'android_slotsufix='))]
    if not slots or len(set(slots)) != 1 or slots[0] not in ('_a', '_b'):
        return '', ''
    slot = slots[0][-1].upper()
    roots = [row for row in mounts.splitlines() if len(row.split()) >= 7 and row.split()[4] == '/']
    if len(roots) != 1:
        return slot, ''
    root = roots[0]
    if ' - overlay ' in root:
        options = root.split(' - overlay ', 1)[1].split()
        if len(options) != 2:
            return slot, ''
        lower = [x[9:] for x in options[1].split(',') if x.startswith('lowerdir=')]
        if len(lower) != 1 or not lower[0].startswith('/') or ':' in lower[0]:
            return slot, ''
        candidates = [r for r in mounts.splitlines() if len(r.split()) >= 7 and r.split()[4] == lower[0]]
        if len(candidates) != 1:
            return slot, ''
        root = candidates[0]
    dev = root.split()[2]
    if not re.fullmatch(r'[0-9]+:[0-9]+', dev):
        return slot, ''
    pairs = dict(row.split('=', 1) for row in uevent(dev).splitlines() if '=' in row)
    label = pairs.get('PARTNAME', '')
    slot_labels = {'rootfs_a':'A', 'rootfs_b':'B', 'system_a':'A', 'system_b':'B'}
    if partition_device is not None:
        roots = [token[5:] for token in tokens if token.startswith('root=')]
        if len(roots) != 1 or not re.fullmatch(r'PARTUUID=[A-Fa-f0-9]{8}(?:-[A-Fa-f0-9]{4}){3}-[A-Fa-f0-9]{12}', roots[0]):
            return slot, ''
        if partition_device(roots[0][9:]) != dev:
            return slot, ''
    return slot, slot_labels.get(label, '')


def partition_device(uuid):
    device = os.stat('/dev/disk/by-partuuid/'+uuid)
    if not stat.S_ISBLK(device.st_mode):
        return ''
    return f'{os.major(device.st_rdev)}:{os.minor(device.st_rdev)}'


def proven_running_slot():
    slot, root = running_slot(slot_text('/proc/cmdline',8192), slot_text('/proc/self/mountinfo'),
                              lambda dev:slot_text('/sys/dev/block/'+dev+'/uevent',4096), partition_device)
    if not slot or root!=slot:
        raise ValueError("Cannot corroborate the current boot slot with the mounted system partition")
    return slot
