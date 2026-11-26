import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
VENV = ROOT / '.venv' / 'Scripts'
TEST_TIMEOUT = 1800
DURATIONS = ROOT / '.ci-durations.json'
JOB_MEMORY = 1 << 30


def environment():
    env = dict(os.environ, PYTHONIOENCODING='utf-8')
    # Without it Windows asks for elevation before an unmanifested exe whose name contains "patch" (MAFDISPATCHPROBE.exe).
    env['__COMPAT_LAYER'] = 'RunAsInvoker'
    return env


def error(message):
    print('::error::' + message)


# A new driver is local-only until it is known to run without game files.
NO_REFERENCE = {'test_distribution.py', 'test_header_composition.py', 'test_interventions.py',
                'test_kept_invented.py', 'test_placeholders.py', 'test_record_layout.py', 'test_status.py'}
GAME_DATA = {'test_jpeg.py', 'test_midi_asset.py', 'test_sound_load.py'}


def needs(test):
    if test.name in NO_REFERENCE:
        return 'none'
    return 'game data' if test.name in GAME_DATA else 'retail'


def available_memory():
    if os.name != 'nt':
        return 0
    import ctypes

    class Status(ctypes.Structure):
        _fields_ = [('dwLength', ctypes.c_ulong), ('dwMemoryLoad', ctypes.c_ulong)] + [
            (name, ctypes.c_ulonglong) for name in ('total', 'available', 'totalPage', 'availPage', 'totalVirtual',
                                                    'availVirtual', 'availExtended')]
    status = Status(dwLength=ctypes.sizeof(Status))
    return status.available if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(status)) else 0


def default_jobs():
    if os.environ.get('RR95_JOBS'):
        return max(1, int(os.environ['RR95_JOBS']))
    cpus = os.cpu_count() or 1
    memory = available_memory()
    return max(1, min(cpus, memory // JOB_MEMORY)) if memory else cpus


def job_timeout(seconds):
    if os.environ.get('RR95_TEST_TIMEOUT'):
        return int(os.environ['RR95_TEST_TIMEOUT'])
    return max(TEST_TIMEOUT, 3 * int(seconds or 0))


def run_job(command, parallel, timeout):
    env = environment()
    scratch = None
    if parallel:
        # MSVC 4.0's cl and LINK write their intermediates to TMP; each job gets its own folder.
        scratch = tempfile.mkdtemp(prefix='rr95-ci-')
        env.update(TMP=scratch, TEMP=scratch)
    began = time.monotonic()
    process = subprocess.Popen(command, cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                               errors='replace')
    try:
        output = process.communicate(timeout=timeout)[0]
        ok = process.returncode == 0
    except subprocess.TimeoutExpired:
        subprocess.run(['taskkill', '/T', '/F', '/PID', str(process.pid)], capture_output=True)
        output, ok = process.communicate()[0] + '\nStopped after %d s' % timeout, False
    finally:
        if scratch:
            shutil.rmtree(scratch, ignore_errors=True)
    return ok, output, time.monotonic() - began


def run_jobs(kind, named, jobs):
    """Run (name, command) pairs, jobs at a time, longest first by the durations the last run recorded. Each
    result prints whole as it finishes. Returns the names that failed."""
    if jobs > 1:
        print('Building once before %d %s run %d at a time' % (len(named), kind, jobs))
        build = subprocess.run(['cmd.exe', '/c', str(ROOT / 'build.bat')], cwd=ROOT, env=environment(),
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace')
        if build.returncode:
            print(build.stdout.rstrip())
            error('build.bat failed before the %s ran' % kind)
            return [name for name, _ in named]
    try:
        recorded = json.loads(DURATIONS.read_text())
    except (OSError, ValueError):
        recorded = {}
    known = recorded.get(kind, {})
    named = sorted(named, key=lambda item: -known.get(item[0], float('inf')))
    failed, took = [], {}
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        running = {pool.submit(run_job, command, jobs > 1, job_timeout(known.get(name))): name
                   for name, command in named}
        for future in as_completed(running):
            name = running[future]
            ok, output, seconds = future.result()
            print('%s  %s (%d s)' % ('PASS' if ok else 'FAIL', name, seconds))
            if ok:
                took[name] = round(seconds, 1)
            if not ok:
                failed.append(name)
                print('::group::%s output' % name)
                print(output.rstrip())
                print('::endgroup::')
    try:
        recorded[kind] = dict(known, **took)
        partial = DURATIONS.with_name('%s.%d' % (DURATIONS.name, os.getpid()))
        partial.write_text(json.dumps(recorded, indent=1, sort_keys=True))
        os.replace(partial, DURATIONS)
    except OSError:
        pass
    return failed


def tests(args):
    drivers = [(test, needs(test)) for test in sorted((ROOT / 'tests').glob('test_*.py'))]
    counts = {kind: sum(1 for _, k in drivers if k == kind) for kind in ('none', 'retail', 'game data')}
    print('%d drivers: %d need neither the retail exe nor game data, %d need the retail exe, %d need game data too'
          % (len(drivers), counts['none'], counts['retail'], counts['game data']))
    if args.needs == 'retail':
        for test, kind in drivers:
            if kind == 'game data':
                print('SKIP  %s: needs a local game-data directory' % test.name)
    start = time.monotonic()
    chosen = [test for test, kind in drivers if args.needs == 'all' or kind == args.needs]
    if not chosen:
        error('No test drivers selected')
        return 1
    failed = run_jobs('drivers', [(test.name, [sys.executable, str(test)]) for test in chosen], args.jobs)
    print('%d run, %d passed, %d failed in %d s' % (len(chosen), len(chosen) - len(failed), len(failed), time.monotonic() - start))
    for name in sorted(failed):
        error(name + ' failed')
    return 1 if failed else 0


def verify(args):
    families = sorted(path.parent.name for path in (ROOT / 'tools' / 'filecheck').glob('*/verify.py'))
    unknown = set(args.family or ()) - set(families)
    if unknown:
        error('no verifier for %s; the families are %s' % (', '.join(sorted(unknown)), ', '.join(families)))
        return 1
    chosen = [family for family in families if not args.family or family in args.family]
    start = time.monotonic()
    failed = run_jobs('verifiers', [(family, [sys.executable, str(ROOT / 'tools' / 'filecheck' / family / 'verify.py'),
                                              '--link-proof']) for family in chosen], args.jobs)
    print('%d run, %d passed, %d failed in %d s' % (len(chosen), len(chosen) - len(failed), len(failed), time.monotonic() - start))
    for name in sorted(failed):
        error(name + ' verifier failed')
    return 1 if failed else 0


def shipping_hash(args):
    config = (ROOT / 'reccmp-project.yml').read_text(encoding='utf-8')
    pinned = re.findall(r'^\s*sha256:\s*([0-9a-f]{64})\s*$', config, re.M)
    if len(pinned) != 1:
        error('Expected one target SHA-256 in reccmp-project.yml')
        return 1
    exe = ROOT / 'build' / 'ROADRASH.EXE'
    if not exe.is_file():
        error('No shipping executable; run build.bat first')
        return 1
    actual = hashlib.sha256(exe.read_bytes()).hexdigest()
    print('build/ROADRASH.EXE SHA-256: ' + actual)
    if actual != pinned[0]:
        error('Shipping executable differs from the retail SHA-256: expected ' + pinned[0])
        return 1
    return 0


def links(args):
    sys.path.insert(0, str(ROOT / 'tools' / 'filecheck'))
    from twin import Mismatch, Twin
    build = ROOT / 'build'
    try:
        pair = Twin(build / 'ROADRASH.EXE', build / 'debug' / 'ROADRASH.EXE')
    except (Mismatch, OSError) as e:
        error("the shipping exe and its debug twin differ beyond the twin's debug directory: %s" % e)
        return 1
    print(pair.summary())
    return 0


def report(args):
    build = ROOT / 'build'
    result = build / 'reccmp.json'
    run = subprocess.run([str(VENV / 'reccmp-reccmp.exe'), '--target', 'ROADRASH', '--silent', '--json', str(result), '--json-diet'],
                         cwd=build, env=environment())
    if run.returncode:
        error('reccmp exited with %d' % run.returncode)
        return 1
    entries = json.loads(result.read_text(encoding='utf-8'))['data']
    stubs = [e for e in entries if e.get('stub')]
    compared = [e for e in entries if not e.get('stub')]
    off = [e for e in compared if e['matching'] != 1.0 or e.get('effective')]
    exact = len(compared) - len(off)
    print('reccmp, on the debug twin build/debug/ROADRASH.EXE: %s of %s compared entries exact, %d stubs' % (
        format(exact, ','), format(len(compared), ','), len(stubs)))
    for e in off:
        print('  %s %s: %.2f%%%s' % (e['address'], e['name'], 100 * e['matching'], ', effective only' if e.get('effective') else ''))
    if off:
        error('%d reccmp entries are not exact' % len(off))
    if exact < args.min_exact:
        error('%s exact entries, below the requested minimum of %s' % (format(exact, ','), format(args.min_exact, ',')))
    return 1 if off or exact < args.min_exact else 0


def main():
    sys.stdout.reconfigure(encoding='utf-8', errors='replace', line_buffering=True)
    parser = argparse.ArgumentParser(description='The checks .github/workflows/decomp.yml runs, also usable by hand.')
    commands = parser.add_subparsers(dest='command', required=True)
    jobs = dict(type=int, default=default_jobs(),
                help='how many run at once (default: $RR95_JOBS, else the CPU count, fewer if free memory is short; '
                     'now %(default)s). Above 1, build.bat runs once first and each job gets its own TMP folder')
    command = commands.add_parser('tests', help='run the regression drivers')
    command.add_argument('--needs', choices=('none', 'retail', 'all'), required=True,
                         help='none: drivers that need neither the retail exe nor game data; retail: those that need the exe; '
                              'all: every driver, game data included')
    command.add_argument('--jobs', **jobs)
    command.set_defaults(handler=tests)
    command = commands.add_parser('verify', help='run the tools/filecheck family verifiers with --link-proof')
    command.add_argument('--family', action='append', help='one family to run (repeatable; default: all)')
    command.add_argument('--jobs', **jobs)
    command.set_defaults(handler=verify)
    command = commands.add_parser('links', help='check that the debug twin is the shipping exe plus its debug directory and records')
    command.set_defaults(handler=links)
    command = commands.add_parser('hash', help='compare the shipping executable with the published retail SHA-256')
    command.set_defaults(handler=shipping_hash)
    command = commands.add_parser('report', help='require every reccmp entry of the debug twin to be exact')
    command.add_argument('--min-exact', type=int, required=True, help='fewer exact entries than this is a regression')
    command.set_defaults(handler=report)
    args = parser.parse_args()
    return args.handler(args)


if __name__ == '__main__':
    sys.exit(main())
