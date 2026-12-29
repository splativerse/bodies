"""A survey covers full footprints in the terrain frame, including poles and the date line."""
import json
import math
import subprocess
import sys

system, sample = sys.argv[1:]
keys = ['bodies.'+name for name in ('loose-depth', 'loose-friction', 'loose-resistance',
                                   'slope-excess', 'loose-active')]


def query(lat=0, lon=180, radius=240000, *, centre=(0,-180), disk=240000, seconds=0,
          host='p5', seed=190, depth=1, friction=0, resistance=0, keep=False):
    args = [system, str(seed)]
    if keep:
        args.append('--keep')
    for field, value, unit in [('latitude', centre[0], 'degree'), ('longitude', centre[1], 'degree'),
                               ('radius', disk, 'm'), ('depth', depth, 'm'), ('friction', friction, ''),
                               ('resistance', resistance, 'm/s2')]:
        if value is not None:
            args.extend(['--set', f'{host}.loose-{field}={value} {unit}'.strip()])
    data = subprocess.check_output(args, timeout=10)
    y, a = map(math.radians, (lat, lon))
    xyz = math.cos(y)*math.sin(a), math.sin(y), math.cos(y)*math.cos(a)
    record = json.loads(subprocess.check_output(
        [sample, '--with=landscape', host, *map(str, xyz), str(seconds), str(radius), '--resolution=2', host],
        input=data, timeout=10))
    return record['targets'][0]


def missing(row, status):
    for field in keys:
        assert row[field]['status'] == status, row[field]
        assert row[field]['value'] is None and row[field]['none'] and 'survey' not in row[field]


east = query()
for field in keys:
    assert east[field]['status'] == 'available', east[field]
    assert east[field]['resolutionM'] == 480000
    if field in keys[:3]:
        assert east[field]['survey']['distanceM'] < 1e-7
assert east[keys[3]]['value'] == east['bodies.slope-downhill']['value']
for other in (query(lon=-180), query(seconds=-120), query(seconds=713), query(keep=True)):
    for field in keys:
        assert math.isclose(east[field]['value'], other[field]['value'], abs_tol=1e-10)

# Longitude is immaterial at the exact pole. The far side is outside.
for pole in [-90, 90]:
    cap = query(lat=pole, lon=42, centre=(pole,-130))
    assert cap[keys[0]]['survey']['distanceM'] < 1e-7
    missing(query(lat=-pole, centre=(pole,0)), 'unsupported')
missing(query(disk=239999), 'unsupported')
missing(query(lat=.1), 'unsupported')
missing(query(disk=9000000), 'unsupported')
missing(query(centre=(None,180)), 'unknown')
missing(query(seed=278, host='p7'), 'inapplicable')
missing(query(seed=10, host='p13'), 'inapplicable')
missing(query(seed=10, host='p3'), 'unknown')
missing(query(seed=1, host='p5.m1', radius=8), 'unsupported')
assert query(depth=None)[keys[3]]['status'] == 'available'
assert query(depth=None)[keys[4]]['status'] == 'unknown'
assert query(friction=None, depth=0)[keys[4]]['value'] == 0
assert query(resistance=None)[keys[4]]['status'] == 'unknown'
