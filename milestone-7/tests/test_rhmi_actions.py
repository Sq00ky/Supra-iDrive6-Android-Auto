#!/usr/bin/env python3
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
"""Keep the XML controls and their registered callbacks independent."""
from pathlib import Path
import re
import xml.etree.ElementTree as ET
from zipfile import ZipFile

root = Path(__file__).resolve().parents[1]
source = (root / 'rhmiapp/nbt_aad_app.cpp').read_text()
constants = dict(re.findall(r'const unsigned\s+(\w+)\s*=\s*(\d+)\s*;', source))
registrations = re.findall(r'addAction\(self,\s*(\w+),\s*&([\w<>:-]+)\)', source)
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
model_ids = [model.get('id') for model in main.find('models')]
assert len(model_ids) == len(set(model_ids)), 'duplicate XML model declaration'
cyrillic = next(c for c in main.iter('checkbox')
                if c.get('text') == 'Extended character set in HUD')
vehicle = next(s for s in main.find('hmiStates') if s.get('text') == 'Car manufacturer')
auto = next(c for c in vehicle.iter('radiobutton') if c.get('text') == 'Auto')
assert cyrillic.get('action') != auto.get('action'), 'Cyrillic and manufacturer Auto share an action'
assert handlers[cyrillic.get('action')] == 'onHudCyrillicToggle'
assert handlers[auto.get('action')] == 'onVehiclePick<0>'
# The original map draft used the same text ID as upstream's Bluetooth prompts.
text_models = {m.get('id'): m.get('textId') for m in main.iter('textIdModel')}
with ZipFile(root / 'rhmiapp/NbtAad_ALL_Texts.zip') as bundle:
    english = dict(line.split('=', 1) for line in bundle.read('en-US.txt').decode().splitlines() if '=' in line)
speech = next(c for c in main.iter('checkbox') if c.get('text') == 'Prompts on car radio (BT, beta)')
assert handlers[speech.get('action')] == 'onSpeechBtToggle'
assert english[text_models[speech.get('textModel')]] == speech.get('text')

row = next(c for c in main.iter('button') if c.get('text') == 'Cluster map profile')
link = main.find(f"actions/hmiAction[@id='{row.get('action')}']")
picker = main.find(f"hmiStates/hmiState[@id='{link.get('target')}']")
assert picker.get('parentId') == '25' and picker.get('textModel') == row.get('model')
assert english[text_models[row.get('model')]] == row.get('text')
choices = list(picker.iter('radiobutton'))
assert [c.get('text') for c in choices] == ['Off', 'Automatic', 'Toyota Supra (J29)', 'BMW G30', 'Rolls-Royce IC High HUD', 'BMW F-series 6WB HUD', 'BMW F-series 6WB HUD (NBT layout)']
for choice, profile in zip(choices, ['MapOff', 'MapAutomatic', 'MapJ29', 'MapG30', 'MapRollsHud', 'MapSixwb', 'MapSixwbNbt']):
    assert handlers[choice.get('action')] == f'onMapProfilePick<{profile}>'
    assert english[text_models[choice.get('textModel')]] == choice.get('text')
    assert main.find(f"models/raBoolModel[@id='{choice.get('model')}']") is not None
    assert f"updateModel({choice.get('model')}, selected == aa_cluster::{profile})" in source

profiles = next(s for s in main.find('hmiStates') if s.get('id') == '54')
street_scroll = next(c for c in profiles.iter('checkbox') if c.get('text') == 'Scroll long street names')
assert street_scroll.find("properties/property[@id='3']").get('value') == 'false'
assert handlers[street_scroll.get('action')] == 'on6wbStreetScrollToggle'
wb_hud = next(c for c in profiles.iter('button') if c.get('text') == '6WB windscreen HUD')
assert wb_hud.find("properties/property[@id='3']").get('value') == 'false'
wb_hud_page = next(s for s in main.find('hmiStates') if s.get('id') == '56')
assert wb_hud_page.get('parentId') == '54'
assert [handlers[c.get('action')] for c in wb_hud_page.iter('radiobutton')] == [
    'on6wbHudPick<0>', 'on6wbHudPick<1>', 'on6wbHudPick<2>', 'on6wbHudPick<3>']

# Show directions (NBT_KOMBI_NAV_APPROACH): a page of its own under Cluster & HUD, one radio button per value, in
# place of the old "Show directions at any distance" checkbox.
row = next(c for c in main.iter('button') if c.get('text') == 'Show directions')
link = main.find(f"actions/hmiAction[@id='{row.get('action')}']")
picker = main.find(f"hmiStates/hmiState[@id='{link.get('target')}']")
assert picker.get('parentId') == '25' and picker.get('textModel') == row.get('model')
assert f"kNavApproachState = {link.get('target')};" in source
assert english[text_models[row.get('model')]] == row.get('text')
choices = list(picker.iter('radiobutton'))
assert [c.get('text') for c in choices] == ['Like iDrive navigation (default)', 'Shortly before the turn',
                                            'In the last mile', 'At any distance']
values = re.search(r'kNavApproachValues\[\] = \{([^}]*)\}', source).group(1)
assert re.findall(r'"(\w+)"', values) == ['idrive', 'time', 'distance', 'off']
models = re.search(r'kNavApproachModels\[\] = \{([^}]*)\}', source).group(1)
assert re.findall(r'\d+', models) == [c.get('model') for c in choices]
for i, choice in enumerate(choices):
    assert handlers[choice.get('action')] == f'onNavApproachPick<{i}>'
    assert english[text_models[choice.get('textModel')]] == choice.get('text')
    assert main.find(f"models/raBoolModel[@id='{choice.get('model')}']") is not None
assert not any(c.get('text') == 'Show directions at any distance' for c in main.iter('checkbox'))

# HUD profiles (NBT_CLUSTER): one radio button per profile, its model at the same index of kClusterModels as its value
# in kClusterValues. BMW G-series (g30, #472) is a choice of its own, so the now playing list can default on for it.
hud = main.find("hmiStates/hmiState[@id='54']")
assert hud.get('parentId') == '25' and english[text_models[hud.get('textModel')]] == 'HUD profiles'
hud_choices = list(hud.iter('radiobutton'))
assert [english[text_models[c.get('textModel')]] for c in hud_choices] == [
    'Toyota Supra (J29)', 'BMW G-series', 'F-series (6WA)', 'F-Series (6WA-F15)', 'F-Series (6WA-F30)',
    '6WB']
cluster_values = re.findall(r'"([\w-]+)"', re.search(r'kClusterValues\[\]\s*=\s*\{([^}]*)\}', source).group(1))
cluster_models = re.findall(r'\d+', re.search(r'kClusterModels\[\]\s*=\s*\{([^}]*)\}', source).group(1))
# The stored choice is found by its position: the older profiles keep theirs, new ones go at the end.
assert cluster_values == ['j29', '6wa', '6wb', '6wa-f15', '6wa-f30', 'g30']
assert len(cluster_models) == len(cluster_values)
assert 'const int kF15Choice = 3;' in source
for choice, value in zip(hud_choices, ['j29', 'g30', '6wa', '6wa-f15', '6wa-f30', '6wb']):
    handler = handlers[choice.get('action')]
    body = source.split(f'bool {handler}(void*, const bmw::Parcel&) {{', 1)[1].split('}', 1)[0]
    index = re.search(r'onClusterPick\((\w+)\)', body).group(1)
    index = 3 if index == 'kF15Choice' else 2 if index == 'k6wbChoice' else int(index)
    assert cluster_values[index] == value, (handler, index, value)
    assert cluster_models[index] == choice.get('model'), (handler, cluster_models[index], choice.get('model'))
    assert main.find(f"models/raBoolModel[@id='{choice.get('model')}']") is not None

# The radio tile checkbox is opt-in: it must exist on the Settings > Audio page, be wired to its own handler and restart
# nbt-aad on the way out like every other Settings control.
radio = next(c for c in main.iter('checkbox') if c.get('text') == 'Show iDrive radio in Android Auto')
assert handlers[radio.get('action')] == 'onRadioTileToggle'
assert english[text_models[radio.get('textModel')]] == radio.get('text')
restart = next(c for c in main.iter('button') if c.get('text') == 'Restart iDrive')
assert handlers[restart.get('action')] == 'onIrebootRow'
assert english[text_models[restart.get('model')]] == restart.get('text')
settings = next(s for s in main.find('hmiStates') if s.get('id') == '23')   # Settings > Audio
assert radio in list(settings.iter('checkbox')), 'radio tile checkbox is not on the Settings page'
assert 'kRadioTileFlag' in source.split('kSettingsFlags[] = {', 1)[1].split('};', 1)[0], \
    'the radio tile flag is not in kSettingsFlags: leaving Settings would not restart nbt-aad'
# The 48 kHz checkbox: Settings > Audio, its own handler and text, and a restart on the way out (nbt-aad reads the
# flag at start).
ent48 = next(c for c in main.iter('checkbox') if c.get('text') == 'Entertainment audio at 48 kHz')
assert handlers[ent48.get('action')] == 'onEnt48kToggle'
assert english[text_models[ent48.get('textModel')]] == ent48.get('text')
assert main.find(f"models/raBoolModel[@id='{ent48.get('model')}']") is not None
assert ent48 in list(settings.iter('checkbox')), '48 kHz checkbox is not on the Settings > Audio page'
assert 'kEnt48kFlag' in source.split('kSettingsFlags[] = {', 1)[1].split('};', 1)[0], \
    'the 48 kHz flag is not in kSettingsFlags: leaving Settings would not restart nbt-aad'

# Display density (DPI): a page of its own under Screen & controls, a value line and five rows.
row = next(c for c in main.iter('button') if c.get('text') == 'Display density (DPI)')
link = main.find(f"actions/hmiAction[@id='{row.get('action')}']")
page = main.find(f"hmiStates/hmiState[@id='{link.get('target')}']")
assert page.get('parentId') == '24' and page.get('textModel') == row.get('model')
assert f"kDpiState      = {link.get('target')};" in source
assert english[text_models[row.get('model')]] == row.get('text')
value = page.find('components/label')
assert main.find(f"models/raDataModel[@id='{value.get('model')}']") is not None
assert f"kDpiValueModel = {value.get('model')};" in source
rows = list(page.iter('button'))
assert [(b.get('text'), handlers.get(b.get('action'), 'hmiAction')) for b in rows] == [
    ('Type a value', 'hmiAction'), ('+1 DPI', 'onDpiStep<1>'), ('+5 DPI', 'onDpiStep<5>'), ('+10 DPI', 'onDpiStep<10>'),
    ('-1 DPI', 'onDpiStep<-1>'), ('-5 DPI', 'onDpiStep<-5>'), ('-10 DPI', 'onDpiStep<-10>'),
    ('Reset to default', 'onDpiReset')]
for b in rows:
    assert english[text_models[b.get('model')]] == b.get('text')
assert 'self->addHandler(kDpiState, kHandlerFocus, dpiPage);' in source
typed = next(b for b in page.iter('button') if b.get('text') == 'Type a value')
link = main.find(f"actions/hmiAction[@id='{typed.get('action')}']")
speller_page = main.find(f"hmiStates/hmiState[@id='{link.get('target')}']")
assert speller_page.get('parentId') == page.get('id') and speller_page.get('textModel') == typed.get('model')
assert english[text_models[typed.get('model')]] == typed.get('text')
speller = speller_page.find('components/input')
assert handlers[speller.get('action')] == 'onDpiKey' and handlers[speller.get('resultAction')] == 'onDpiTypedOk'
assert main.find(f"models/raDataModel[@id='{speller.get('resultModel')}']") is not None
assert f"kDpiTypedModel = {speller.get('resultModel')};" in source
for ev, target in (('kEvDpiPage', page.get('id')), ('kEvDpiInput', speller_page.get('id'))):
    eid = re.search(ev + r'\s*=\s*(\d+);', source).group(1)
    assert main.find(f"events/focusEvent[@id='{eid}']").get('target') == target, ev

# Controller buttons (#474): a page under Screen & controls, one press-a-button page per function, two layout rows.
row = next(c for c in main.iter('button') if c.get('text') == 'Controller buttons')
link = main.find(f"actions/hmiAction[@id='{row.get('action')}']")
page = main.find(f"hmiStates/hmiState[@id='{link.get('target')}']")
assert page.get('parentId') == '24' and page.get('textModel') == row.get('model')
assert f"kKeysState     = {link.get('target')};" in source
assert english[text_models[row.get('model')]] == row.get('text')
fns = list(page.iter('button'))
assert [b.get('text') for b in fns] == ['Call', 'Media', 'Navigation', 'Play / Pause', 'Next track', 'Previous track',
                                        'Voice assistant', 'iDrive only, not Android Auto']
first = int(constants['kKeysFnState0'])
ev0 = int(constants['kEvKeysFn0'])
for i, b in enumerate(fns):
    assert english[text_models[b.get('model')]] == b.get('text')
    target = main.find(f"actions/hmiAction[@id='{b.get('action')}']").get('target')
    assert int(target) == first + i, (b.get('text'), target)
    fpage = main.find(f"hmiStates/hmiState[@id='{target}']")
    assert fpage.get('parentId') == page.get('id') and fpage.get('textModel') == b.get('model')
    assert fpage.find('components/label').get('model') == constants['kKeysNowModel']
    assert fpage.find('components/list').get('model') == constants['kKeysTextModel']
    assert main.find(f"events/focusEvent[@id='{ev0 + i}']").get('target') == target
    assert f'addFocusHandler(self, kKeysFnState0 + {i}, &onKeysFnFocus<{i}>);' in source
assert main.find(f"models/raDataModel[@id='{constants['kKeysNowModel']}']") is not None
assert main.find(f"models/raListModel[@id='{constants['kKeysTextModel']}']") is not None
radios = list(page.iter('radiobutton'))
assert [(r.get('text'), handlers[r.get('action')]) for r in radios] == [('Standard layout', 'onKeysPreset<0>'),
                                                                        ('ID4 layout', 'onKeysPreset<1>')]
assert [r.get('model') for r in radios] == [constants['kKeysStdModel'], constants['kKeysId4Model']]
for r in radios:
    assert english[text_models[r.get('textModel')]] == r.get('text')
assert main.find(f"events/focusEvent[@id='{constants['kEvKeysPage']}']").get('target') == page.get('id')
assert 'addFocusHandler(self, kKeysState, &onKeysFocus);' in source
for tid in (constants['kKeysPressText'], constants['kKeysSavedText']):
    assert tid in english, tid
assert 'BACK or MENU' in english[constants['kKeysPressText']] and 'first open' in english[constants['kKeysPressText']]

# Every Settings control restarts nbt-aad when Settings is left: each checkbox flag is in kSettingsFlags, and the
# non-flag choices are compared in settingsBackOnMainPage. Leaving means our menu (state 10) or Android Auto (13).
listed = source.split('kSettingsFlags[] = {', 1)[1].split('};', 1)[0]
toggled = set(re.findall(r'toggleFlagFile\((k\w+Flag)', source))
assert toggled, 'no toggleFlagFile calls found'
missing = sorted(f for f in toggled if f not in listed)
assert not missing, ('checkbox flags that would not restart nbt-aad', missing)
back = source.split('void settingsBackOnMainPage() {', 1)[1].split('\n}\n', 1)[0]
for choice in ('readVehicleChoice()', 'clusterChoice()', 'favouriteDisabledPath()', 'navApproachChoice()',
               'mapProfileNow()', 'dpiSaved()', 'keysFileText()'):
    assert choice in back, ('Settings choice not compared on the way out', choice)
assert main.find("hmiStates/hmiState[@id='24']/components/button[@action='431']") is not None
assert main.find("actions/hmiAction[@id='431']").get('target') == '55'
assert handlers['432'] == 'onVolumeStylePick<nbt::kVolumeBmwMode>'
assert handlers['434'] == 'onVolumeStylePick<nbt::kVolumeClassicMode>'
for focus in ('bool onMenuFocus(', 'bool onAaFocus('):
    body = source.split(focus, 1)[1].split('\n}\n', 1)[0]
    assert 'settingsBackOnMainPage();' in body, ('Settings visit not closed in', focus)
# The radio tile and Bluetooth source switch live on the same page and use distinct labels.
audio = main.find("hmiStates/hmiState[@id='23']/components")
bt = audio.find("checkbox[@action='181']")
assert handlers[bt.get('action')] == 'onBtAutoSourceToggle'
assert main.find("models/textIdModel[@id='183']").get('textId') == '59'
assert bt.get('textModel') == '183' and bt.get('model') == '182'
assert 'kNoBtAutoSourceFlag' in source.split('kSettingsFlags[] = {', 1)[1].split('};', 1)[0]
print('test_rhmi_actions: all passed')
