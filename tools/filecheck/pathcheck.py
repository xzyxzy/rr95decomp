"""Exercise verifier CLI/environment reference paths and both links with spaced object paths.

Run after the normal build. This is an optional integration check requiring the
pinned anniversary image, not part of the retail-only regression drivers.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
DECOMP = HERE.parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference', type=Path, default=os.environ.get('RR95_ANNIVERSARY_EXE'),
                        required=not os.environ.get('RR95_ANNIVERSARY_EXE'),
                        help='your anniversary executable (or set RR95_ANNIVERSARY_EXE)')
    parser.add_argument('--out', type=Path, default=DECOMP / 'build/verifier-path-check')
    parser.add_argument('--family', action='append', choices=sorted(p.parent.name for p in HERE.glob('*/verify.py')))
    args = parser.parse_args()
    reference = args.reference.resolve(strict=True)
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    # Launch from outside each probe's output directory. Resolving the path only
    # during hashing is insufficient: the native probe changes cwd again.
    cwd = DECOMP
    relative = os.path.relpath(reference, cwd)
    families = args.family or sorted(p.parent.name for p in HERE.glob('*/verify.py'))
    results = []
    for family in families:
        for mode in ('argument', 'environment'):
            folder = out / (family + ' ' + mode)
            env = dict(os.environ, PYTHONIOENCODING='utf-8', PYTHONUTF8='1')
            env.pop('RR95_ANNIVERSARY_EXE', None)
            command = [sys.executable, str(HERE / family / 'verify.py'), '--link-proof', '--out', str(folder)]
            if mode == 'argument':
                command += ['--reference', relative]
            else:
                env['RR95_ANNIVERSARY_EXE'] = relative
            print('Checking %s: relative %s reference and spaced link inputs' % (family, mode), flush=True)
            log = out / (family + '-' + mode + '.log')
            with log.open('w', encoding='utf-8') as output:
                output.write(subprocess.list2cmdline(command) + '\n')
                output.flush()
                result = subprocess.run(command, cwd=cwd, env=env, stdout=output, stderr=subprocess.STDOUT,
                                        timeout=3600)
            results.append({'family': family, 'reference_mode': mode, 'returncode': result.returncode,
                            'log': str(log)})
            (out / 'result.json').write_text(json.dumps(results, indent=2) + '\n', encoding='utf-8')
            if result.returncode:
                raise RuntimeError('Verifier path check failed; see ' + str(log))
            report = json.loads((folder / 'result.json').read_text())
            if not report.get('normal_outputs_unchanged') or not report.get('link_proof'):
                raise RuntimeError('Verifier did not complete both links and its protected-input check: ' + family)
            print('PASS: %s %s' % (family, mode), flush=True)
    print('PASS: %d verifier runs with relative references and spaced object paths' % len(results))


if __name__ == '__main__':
    main()
