"""The optional ice field follows the body's orbit across changes of probe direction."""
import json
import math
import subprocess
import sys

system, sample = sys.argv[1:]
option = '--with=regional-ice'
key = 'bodies.column-regional-ice'
module = 'bodies.atmosphere.regional-ice'


def schema(*options):
    return json.loads(subprocess.check_output([sample, *options, '--schema']))


default = schema()
enabled = schema(option)
assert not any(p['name'] == key for p in default['providers'])
assert not any(e['name'] == module for e in default['extensions'])
provider, = [p for p in enabled['providers'] if p['name'] == key]
assert provider['kinds'] == ['planet'] and provider['unit'] == ''
extensions = {e['name']: e['requires'] for e in enabled['extensions']}
assert extensions[module] and extensions[module] == extensions['bodies.atmosphere.epoch-ice']

world = subprocess.check_output([system, '704', '--with', 'climate'])


def inspect(angle, *options):
    # Continue along a meridian past both poles into the opposite hemisphere.
    y, z = (0, 0) if angle is None else (math.sin(math.radians(angle)), math.cos(math.radians(angle)))
    args = [sample, *options, 'p2', '0', str(y), str(z), '36000', '0', 'p2']
    return json.loads(subprocess.check_output(args, input=world))['targets'][0]


plain = inspect(None)
report = inspect(None, option)
field = report.pop(key)
assert plain == report
assert field['status'] == 'available' and field['value'] == 12
assert [r['latitudeDeg'] for r in field['zones']] == list(range(-90, 91, 10))
for angle in (-100, -90, -80, 80, 90, 100):
    data = inspect(angle, option)
    assert data[key] == field
    point = data['bodies.column-epoch-ice']
    latitude = round(math.degrees(math.asin(math.sin(math.radians(angle)))))
    row = field['zones'][(latitude + 90) // 10]
    assert point['status'] == row['status']
    if point['status'] == 'available':
        assert point['value'] == row['iceKgM2'] and point['latitudeDeg'] == latitude
    else:
        assert point['none'] == row['none'] and 'iceKgM2' not in row


def field_at(seed, host, *settings, seconds=36000, angle=0):
    args = [system, str(seed), '--with', 'climate']
    for setting in ('ice-source=regional', *settings):
        args += ['--set', host + '.level-' + setting]
    catalogue = subprocess.check_output(args)
    lat = math.radians(angle)
    cmd = [sample, host, '0', str(math.sin(lat)), str(math.cos(lat)), str(seconds), '0', host]
    return json.loads(subprocess.check_output(cmd, input=catalogue))['targets'][0]


wind = 'east-wind=25 m/s'
extinction = 'ice-extinction=0.25 m2/kg'
# Opting one body into the regional solve leaves unrelated targets alone.
selected = subprocess.check_output([system, '704', '--with', 'climate', '--set', 'p2.level-ice-source=regional'])
for options in ([], [option]):
    args = [sample, *options, 'p2', '0', '1', '0', '36000', '0', 'p2', 'p3']
    host, other = json.loads(subprocess.check_output(args, input=selected))['targets']
    assert key in host and (key in other) == bool(options)

supply_key = 'bodies.column-ice-supply'
optics_key = 'bodies.column-ice-optics'
sheet_key = 'bodies.column-ice-sheet'
for seed, host in [(276, 'p1'), (528, 'p15'), (663, 'p9'), (704, 'p2')]:
    row = field_at(seed, host, wind, extinction)
    estimates = row[key]
    supply, optics, sheet = (row[name] for name in (supply_key, optics_key, sheet_key))
    area = mass = 0
    for zone in estimates['zones']:
        if zone['status'] == 'available':
            lat = zone['latitudeDeg']
            fraction = (math.sin(math.radians(min(lat+5, 90))) - math.sin(math.radians(max(lat-5, -90)))) / 2
            area += fraction
            mass += fraction * zone['iceKgM2']
    assert supply['source'] == key and 'parcel' not in supply and 'band' not in supply
    info = supply['regional']
    assert info['step'] == estimates['step'] and info['available'] == estimates['value']
    assert math.isclose(info['areaFraction'], area) and math.isclose(supply['value'], mass/area)
    assert math.isclose(optics['value'], mass/area*.25)
    assert sheet['regional'] == info and 'band' not in sheet
    assert math.isclose(sheet['radiusRatio'], 1 + info['centroidM']/supply['referenceM'])
    assert (sheet['width'],sheet['height']) == (1024,512)
    assert sheet['probe']['supplyStatus'] == estimates['zones'][9]['status']
    print(seed, host, info['available'], area, supply['value'], info['centroidM'], sheet['value'])

# A different probe cannot move the map. Within the same season, only its phase changes.
for seconds, latitude in [(36000, 0), (36001, 70), (12957624, 80), (36000, -90)]:
    data = field_at(704, 'p2', wind, extinction, seconds=seconds, angle=latitude)
    current = data[sheet_key]
    assert current['detail'] == sheet['detail']
    assert (current['rgbaSha256'] == sheet['rgbaSha256']) == (seconds != 12957624)
    assert (current['phaseRad'] == sheet['phaseRad']) == (seconds == 36000)
    if latitude == 0:
        probe = current['probe']
        assert probe['opticalDepth'] == probe['resolvedDepth'] == 0 and probe['none'] == data[key]['zones'][9]['none']

clear = field_at(704, 'p2', wind, 'ice-extinction=0 m2/kg')
assert clear[supply_key] == row[supply_key] and clear[sheet_key]['value'] == 0 and 'rgbaSha256' not in clear[sheet_key]
for extra in ('ice-latitude=80 degree', 'temperature-min=240 K', 'upper-east-wind=10 m/s', 'ice-slip=0.5',
              'ice-taper=0'):
    assert field_at(704, 'p2', wind, extinction, extra)[sheet_key]['status'] == 'unsupported'
assert field_at(704, 'p2', wind, 'ice-retained=0.5', 'ice-particles=1000000 1/m2')[optics_key]['status'] == 'unsupported'
for seed, host, status in [(10, 'p9', 'inapplicable'), (5775, 'p5', 'inapplicable'), (685713, 'p2', 'unknown')]:
    data = field_at(seed, host, wind, extinction)
    for name in (key, supply_key, optics_key, sheet_key):
        assert data[name]['status'] == status and data[name]['value'] is None
