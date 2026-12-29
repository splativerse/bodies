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
