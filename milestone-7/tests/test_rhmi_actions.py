#!/usr/bin/env python3
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
"""Keep the XML controls and their registered callbacks independent."""
from pathlib import Path
import re
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[1]
source = (root / 'rhmiapp/nbt_aad_app.cpp').read_text()
constants = dict(re.findall(r'const unsigned\s+(\w+)\s*=\s*(\d+)\s*;', source))
registrations = re.findall(r'addAction\(self,\s*(\w+),\s*&([\w<>]+)\)', source)
handlers = {}
for action, callback in registrations:
    action = constants.get(action, action)
    assert action.isdigit(), ('unresolved action ID', action)
    assert action not in handlers, ('duplicate callback registration', action,
                                    handlers.get(action), callback)
    handlers[action] = callback

apps = ET.parse(root / 'rhmiapp/NbtAad.xml').getroot().findall('pluginApp')
for app in apps:
    actions = [a.get('id') for a in app.find('actions')]
    assert len(actions) == len(set(actions)), 'duplicate XML action declaration'
    for action in app.find('actions').findall('raAction'):
        assert action.get('id') in handlers, ('unregistered XML action', action.attrib)

main = apps[0]
cyrillic = next(c for c in main.iter('checkbox')
                if c.get('text') == 'Extended character set in HUD')
vehicle = next(s for s in main.find('hmiStates') if s.get('text') == 'Car manufacturer')
auto = next(c for c in vehicle.iter('radiobutton') if c.get('text') == 'Auto')
assert cyrillic.get('action') != auto.get('action'), 'Cyrillic and manufacturer Auto share an action'
assert handlers[cyrillic.get('action')] == 'onHudCyrillicToggle'
assert handlers[auto.get('action')] == 'onVehiclePick<0>'
# The radio tile checkbox is opt-in: it must exist on the Settings page, be wired to its own handler and restart
# nbt-aad on the way out like every other Settings control.
radio = next(c for c in main.iter('checkbox') if c.get('text') == 'Show iDrive radio in Android Auto')
assert handlers[radio.get('action')] == 'onRadioTileToggle'
settings = next(s for s in main.find('hmiStates') if s.get('id') == '14')
assert radio in list(settings.iter('checkbox')), 'radio tile checkbox is not on the Settings page'
assert 'kRadioTileFlag' in source.split('kSettingsFlags[] = {', 1)[1].split('};', 1)[0], \
    'the radio tile flag is not in kSettingsFlags: leaving Settings would not restart nbt-aad'
pad = next(c for c in settings.iter('checkbox') if c.get('text') == 'iDrive touchpad (i3, beta)')
assert handlers[pad.get('action')] == 'onTouchpadToggle'
for attr in ('id', 'model', 'textModel'):
    assert sum(el.get('id') == pad.get(attr) for el in main.iter()) == 1, ('touchpad ID collision', attr)
label = next(el for el in main.iter('textIdModel') if el.get('id') == pad.get('textModel'))
assert sum(el.get('textId') == label.get('textId') for el in main.iter('textIdModel')) == 1, 'touchpad text ID collision'
print('test_rhmi_actions: all passed')
