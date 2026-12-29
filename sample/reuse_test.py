"""Restart each process and compare complete observations with the cold path."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

system, sample, looks, plate, scenes, gui = sys.argv[1:]
source = 'p2.level-ice-source=regional'
sheet = 'bodies.column-ice-sheet'


def catalogue(wind=25, extinction=0.25, *extra):
    args = [system, '704', '--with', 'climate']
    for prop in (source, f'p2.level-east-wind={wind} m/s', f'p2.level-ice-extinction={extinction} m2/kg', *extra):
        args.extend(['--set', prop])
    return subprocess.check_output(args)


def run(args, data, root, off=False):
    env = dict(os.environ, XDG_CACHE_HOME=str(root), SPLATIVERSE_ICE_CACHE_TRACE='1')
    env.pop('SPLATIVERSE_ICE_CACHE', None)
    if off:
        env['SPLATIVERSE_ICE_CACHE'] = 'off'
    result = subprocess.run(args, input=data, env=env, capture_output=True, timeout=30, check=True)
    trace = [line for line in result.stderr.decode().splitlines() if line.startswith('ice-pattern ')]
    return result.stdout, trace


with tempfile.TemporaryDirectory() as directory:
    base = Path(directory)
    root = base / 'cache'
    cache = root / 'splativerse' / 'bodies' / 'ice'
    original = catalogue()
    hits = ['ice-pattern regional hit', 'ice-pattern detail hit']

    def inspect(data=original, epoch=343707, equator=False, path=root):
        y, z = ('0', '1') if equator else ('0.984807753012208', '0.1736481776669304')
        args = [sample, 'p2', '0', y, z, str(epoch), '0', 'p2']
        cold, trace = run(args, data, path, off=True)
        assert not trace
        live, trace = run(args, data, path)
        assert live == cold
        return json.loads(live)['targets'][0][sheet], trace

    fact, events = inspect()
    assert events == ['ice-pattern regional miss', 'ice-pattern regional stored',
                      'ice-pattern detail miss', 'ice-pattern detail stored']
    assert fact['probe']['supplyStatus'] == 'available'
    coarse, = cache.glob('regional-*')
    detail, = cache.glob('detail-*')
    stamps = [p.stat().st_mtime_ns for p in (coarse, detail)]
    if gui == '1':
        forms = ('planet ground bare ice air\nsun toward\n'
                 'distant light picture sheet sheet-band sheet-detail sheet-depth16 track focus\nfar-lights\nepoch')
        maps = base / 'maps'
        maps.mkdir()
        view, events = run([looks, 'p2', '--place', 'globe', '--epoch', '343707', '--ray-forms', forms,
                            '--scenes', scenes, '--plate', plate, '--maps', str(maps)], original, root)
        rendered = json.loads(view)['render']['p2']['sheet']
        assert events == hits and rendered['actual'] == 'sheet'
        assert rendered['rgbaSha256'] == fact['rgbaSha256'] and rendered['depth'] == fact['value']
    assert inspect() == (fact, hits)
    gap, events = inspect(epoch=343706, equator=True)
    assert events == hits and gap['phaseRad'] != fact['phaseRad']
    assert gap['probe']['supplyStatus'] == 'unsupported' and gap['probe']['none']
    assert gap['probe']['resolvedDepth'] == 0
    reverse, events = inspect(catalogue(-25))
    assert events == hits and reverse['phaseRad'] == -fact['phaseRad']
    assert [p.stat().st_mtime_ns for p in (coarse, detail)] == stamps

    # Same-size damage defeats size-only validation. A short detail file
    # must recover independently of the repaired coarse distribution.
    raw = bytearray(coarse.read_bytes())
    raw[64] ^= 1
    coarse.write_bytes(raw)
    repaired, events = inspect()
    assert repaired == fact and events == ['ice-pattern regional miss', 'ice-pattern regional stored', hits[1]]
    detail.write_bytes(b'short')
    repaired, events = inspect()
    assert repaired == fact and events == [hits[0], 'ice-pattern detail miss', 'ice-pattern detail stored']
    assert inspect() == (fact, hits)

    for data, epoch in [(original, 343708), (catalogue(0), 343707), (catalogue(25, 0.25, 'p2.pressure=0.45 bar'), 343707)]:
        changed, events = inspect(data, epoch)
        assert events == ['ice-pattern regional miss', 'ice-pattern regional stored', hits[1]]
        assert changed['rgbaSha256'] != fact['rgbaSha256']
        assert changed['detail']['rgbaSha256'] == fact['detail']['rgbaSha256']
    assert changed['detail']['repeats'] != fact['detail']['repeats']
    # A direct-mapped slot can collide on rewind. Reuse after the rewind
    # must still be exact, including all refusal and probe metadata.
    assert inspect()[0] == fact
    assert inspect() == (fact, hits)
    stronger, events = inspect(catalogue(25, 0.5))
    assert events[0] == 'ice-pattern regional miss' and stronger['value'] == 2*fact['value']
    clear, events = inspect(catalogue(25, 0))
    assert not events and clear['value'] == 0
    conflict, events = inspect(catalogue(25, 0.25, 'p2.level-ice-latitude=80 degree'))
    assert not events and conflict['status'] == 'unsupported'
    blocked = base / 'file'
    blocked.write_text('no cache directory')
    uncached, events = inspect(path=blocked)
    assert uncached == fact and events == ['ice-pattern regional miss', 'ice-pattern detail miss']
