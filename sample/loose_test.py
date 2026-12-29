"""A survey covers full footprints in the terrain frame, including poles and the date line."""
import json
import math
import subprocess
import sys

system, sample = sys.argv[1:]
keys = ['bodies.'+name for name in ('loose-depth', 'loose-friction', 'loose-resistance',
                                   'slope-excess', 'loose-active')]


def query(lat=0, lon=180, radius=240000, *, centre=(0,-180), disk=240000, seconds=0,
          host='p5', seed=190, depth=1, friction=0, resistance=0, keep=False,
          mass=None, density=None, cohesion=None, deposit=None, extent=None):
    args = [system, str(seed)]
    if keep:
        args.append('--keep')
    for field, value, unit in [('latitude', centre[0], 'degree'), ('longitude', centre[1], 'degree'),
                               ('radius', disk, 'm'), ('depth', depth, 'm'), ('friction', friction, ''),
                               ('resistance', resistance, 'm/s2'), ('mass-area', mass, 'kg/m2'),
                               ('deposit-mass', deposit, 'kg'), ('deposit-radius', extent, 'm'),
                               ('bulk-density', density, 'kg/m3'), ('cohesion', cohesion, 'Pa')]:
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

# Keep the slope and its support fixed. Vary mass, packing and shear strength separately.
inventory = ['bodies.loose-'+key for key in ('mass-area', 'bulk-density', 'cohesion')]
depth, friction, resistance, excess, active = keys
schema = json.loads(subprocess.check_output([sample, '--with=landscape', '--schema'], timeout=10))
extensions = {e['name']: e['requires'] for e in schema['extensions']}
for name in ('bodies.surface.loose-inventory', 'bodies.surface.mobility'):
    needs = {(r['kind'], r['name'], r['unit']) for r in extensions[name] if r['type'] == 'property'}
    for kind in ('planet', 'moon'):
        assert {(kind, 'loose-mass-area', 'kg/m2'), (kind, 'loose-bulk-density', 'kg/m3'),
                (kind, 'loose-cohesion', 'Pa')} <= needs

mineral = dict(lon=0, centre=(0,0), disk=250000, mass=240, density=1200, cohesion=3,
               depth=None, resistance=None)
rock = query(**mineral)
assert rock['bodies.interface-material']['value'] == 'mineral'
assert rock[depth]['value'] == .2 and rock[resistance]['value'] == .0125
assert rock[active]['value'] == rock[excess]['value'] == 0
assert 'mass per slope area' in rock[depth]['validity'] and 'cohesion' in rock[resistance]['validity']
for key, unit in zip(inventory, ('kg/m2', 'kg/m3', 'Pa')):
    assert rock[key]['unit'] == unit
for key in inventory + keys[:3]:
    assert rock[key]['survey'] == rock[depth]['survey'] and rock[key]['resolutionM'] == 500000
assert rock[active]['resolutionM'] == 480000
for other in (query(**mineral, seconds=-10), query(**mineral, keep=True)):
    for key in inventory + keys:
        assert other[key] == rock[key]

heavier = query(**dict(mineral, mass=480))
assert heavier[depth]['value'] == .4 and heavier[resistance]['value'] == .00625
assert heavier[active]['value'] == 1
assert math.isclose(heavier[excess]['value'], rock['bodies.slope-downhill']['value'] - .00625)
assert query(**dict(mineral, mass=480, friction=.01))[active]['value'] == 0
packed = query(**dict(mineral, density=1600))
assert packed[depth]['value'] == .15 and packed[resistance] == rock[resistance]
for key in ('site-grade', 'slope-downhill', 'fragment-area', 'regolith-depth'):
    assert heavier['bodies.'+key] == packed['bodies.'+key] == rock['bodies.'+key]

ice = dict(mineral, seed=1, host='p5.m1', radius=26582, disk=26582, mass=120, density=600, cohesion=1)
moon = query(**ice)
assert moon['bodies.interface-material']['value'] == 'ice'
assert moon[depth]['value'] == .2 and moon[resistance]['value'] == 1/120 and moon[active]['value'] == 0
free = query(**dict(ice, cohesion=0))
assert free[active]['value'] == 1 and free[excess]['value'] == moon['bodies.slope-downhill']['value']
empty = query(**dict(ice, mass=0, density=None, cohesion=None, friction=None))
assert empty[depth]['value'] == empty[active]['value'] == 0
assert empty[resistance]['status'] == 'inapplicable'
assert query(**dict(ice, cohesion=None))[active]['status'] == 'unknown'
unpacked = query(**dict(ice, density=None))
assert unpacked[depth]['status'] == unpacked[active]['status'] == 'unknown'
assert unpacked[resistance] == moon[resistance]
for change, status in [({'mass': None}, 'unknown'), ({'depth': 1}, 'unsupported'),
                       ({'resistance': 0}, 'unsupported')]:
    row = query(**{**ice, **change})
    for key in (depth, resistance, active):
        assert row[key]['status'] == status and row[key]['value'] is None
for change, status in [({'disk': 239999}, 'unsupported'), ({'seed': 278, 'host': 'p7'}, 'inapplicable')]:
    row = query(**{**mineral, **change})
    missing(row, status)
    assert all(row[key]['status'] == status and 'survey' not in row[key] for key in inventory)

# One shared edge per pair. The map is a closed transfer trial. No material
# can leave the disk, even when it reaches an excluded square.
exchange = 'bodies.loose-exchange'
assert 'bodies.surface.loose-exchange' in extensions
for other in (rock, heavier, packed, moon, free, empty):
    fact = other[exchange]
    assert fact['status'] == 'available' and fact['unit'] == 'kg'
    grid = other['bodies.landscape-spacing']
    assert fact['resolutionM'] == grid['value']
    trial = fact['exchange']
    assert trial['order'] == grid['grid']['order']
    changes = trial['netKg']
    assert len(changes) == grid['grid']['side']**2 and changes[0] is None
    assert fact['value'] == changes[len(changes)//2]
    assert 0 <= trial['movedKg'] <= trial['stockKg']
    assert abs(math.fsum(x for x in changes if x is not None)) <= 1e-12*trial['movedKg']
assert empty[exchange]['exchange']['stockKg'] == 0
assert free[exchange]['exchange']['movedKg'] > moon[exchange]['exchange']['movedKg']
assert packed[exchange] == rock[exchange]
assert east[exchange]['status'] == unpacked[exchange]['status'] == 'unknown'
assert query(**dict(mineral, disk=239999))[exchange]['status'] == 'unsupported'
assert query(**dict(mineral, resistance=0))[exchange]['status'] == 'unsupported'

# Same deposit, different chart centres. Positive mass can arrive at a
# depleted centre. Never infer a layer on an unobserved or submerged cell.
def cap_case(options, **updates):
    return query(**dict(options, **updates))


cap = dict(ice, deposit=1e9, extent=12000, mass=None, disk=60000, cohesion=0)
source = 'bodies.loose-mass-area'
for config in (cap, dict(mineral, deposit=1e9, extent=144000, mass=None, disk=600000, cohesion=0)):
    near = cap_case(config)
    off = cap_case(config, lon=.75)
    partial = cap_case(config, lon=6)
    assert 0 < off[source]['value'] < near[source]['value']
    assert off[depth]['value'] == off[source]['value']/config['density']
    for row in (near, off, partial):
        result = row[exchange]['exchange']
        assert row[source]['deposit'] == dict(massKg=config['deposit'], radiusM=config['extent'],
                                            cellM=row['bodies.landscape-spacing']['value'])
        assert math.isclose(sum(x or 0 for x in result['initialKg']), result['stockKg'], rel_tol=1.e-12)
        for kg, net in zip(result['initialKg'], result['netKg'], strict=True):
            assert (kg is None) == (net is None)
            if kg is not None:
                assert kg >= 0 and kg+net >= 0
        assert abs(math.fsum(x or 0 for x in result['netKg'])) <= result['movedKg']*1.e-12
    assert math.isclose(near[exchange]['exchange']['stockKg'], 1e9, rel_tol=1.e-10)
    assert math.isclose(off[exchange]['exchange']['stockKg'], 1e9, rel_tol=1.e-10)
    assert 0 < partial[exchange]['exchange']['stockKg'] < .95e9
    rewind = cap_case(config, seconds=-10, keep=True)
    for key in (source, depth, exchange):
        assert near[key] == rewind[key]

at_edge = cap_case(cap, lon=-3.7)
assert at_edge[depth]['value'] == at_edge[active]['value'] == 0
assert at_edge[resistance]['status'] == 'inapplicable' and at_edge[exchange]['value'] > 0
for missing_key in ('friction','cohesion','density'):
    assert cap_case(cap, lon=-3.7, **{missing_key: None})[exchange]['status'] == 'unknown'
depleted = cap_case(cap, deposit=0, density=None, friction=None, cohesion=None)
assert depleted[depth]['value'] == depleted[exchange]['exchange']['stockKg'] == 0
for updates, status in [({'extent': None}, 'unknown'), ({'deposit': None}, 'unknown'),
                        ({'mass': 5}, 'unsupported'), ({'depth': 1}, 'unsupported'),
                        ({'extent': 60001}, 'unsupported'), ({'extent': 100}, 'unsupported')]:
    control = cap_case(cap, **updates)
    for key in (source, depth, exchange):
        assert control[key]['status'] == status

# The same cap crosses 180 degrees. A stated centre at a pole is
# independent of the meridian used to describe the deposit.
for a, b in ((dict(lon=179.875, centre=(0,180)), dict(lon=179.875, centre=(0,-180))),
             (dict(lat=90, centre=(90,0)), dict(lat=90, centre=(90,123)))):
    left, right = cap_case(cap, **a), cap_case(cap, **b)
    assert math.isclose(left[source]['value'],right[source]['value'],rel_tol=1e-12)
    assert math.isclose(left[exchange]['exchange']['stockKg'],1e9,rel_tol=1e-10)
    assert math.isclose(left[exchange]['exchange']['movedKg'],right[exchange]['exchange']['movedKg'],rel_tol=1e-11)
