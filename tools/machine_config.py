"""Reader for machine/machines.json, the registry of machine build targets.

The file is a JSON array of objects with "machine" (the target name, also the
MACHINE= value), "friendly_name" and "pcb" (the stem of machine/pcb/<pcb>.c).
tools/check_device_docs.py imports this module; upstream's copy of that script
does too, but upstream never added the module.
"""
import json

REQUIRED = ('machine', 'friendly_name', 'pcb')


class MachineConfigError(Exception):
    """machines.json is unreadable or an entry is malformed."""


def load_machine_configs(path):
    """Return {machine: entry} for every entry of the registry at path."""
    try:
        with open(path, encoding='utf-8') as fh:
            entries = json.load(fh)
    except (OSError, ValueError) as exc:
        raise MachineConfigError('cannot read %s: %s' % (path, exc))
    if not isinstance(entries, list):
        raise MachineConfigError('must contain a JSON array')
    configs = {}
    for index, entry in enumerate(entries, 1):
        if not isinstance(entry, dict):
            raise MachineConfigError('entry %d is not an object' % index)
        for key in REQUIRED:
            if not isinstance(entry.get(key), str) or not entry[key]:
                raise MachineConfigError(
                    'entry %d (%s): "%s" must be a non-empty string'
                    % (index, entry.get('machine', '?'), key))
        if entry['machine'] in configs:
            raise MachineConfigError(
                'machine %s is listed twice' % entry['machine'])
        configs[entry['machine']] = entry
    return configs
