"""The file a family verifier compiles for a unit of src.

A unit with an intervention record, interventions/UNIT.json, is built from the copy the build's overlay
tool writes, with the record's declarations inserted ahead of their anchors (docs/INTERVENTIONS.md). A
verifier that compiled such a unit straight from src would compile something the build does not. So it
compiles the same copy, written here by the same tool into the verifier's own output folder, and derives
its variants of the unit (a truncation at a section marker, a negative control) from that copy's text, so
each variant keeps the insertions that stand ahead of it. A unit with no record is its own file.
"""
import shutil
import subprocess
from pathlib import Path

DECOMP = Path(__file__).resolve().parents[2]
TOOL = DECOMP / 'build' / 'overlay' / 'overlay.exe'


def record(source):
    """The unit's intervention record, or None. Only units directly in src have records."""
    source = Path(source).resolve()
    if source.parent != (DECOMP / 'src').resolve():
        return None
    path = DECOMP / 'interventions' / (source.stem + '.json')
    return path if path.is_file() else None


def unit_source(source, out):
    """The file to compile and read for this unit: src's own file, or the overlaid copy under out/overlay."""
    source = Path(source)
    found = record(source)
    if not found:
        return source
    if not TOOL.is_file():
        raise ValueError('%s has an intervention record and %s is missing: run build.bat first' % (source.name, TOOL))
    tree = Path(out) / 'overlay' / source.stem
    shutil.rmtree(tree, ignore_errors=True)
    (tree / 'src').mkdir(parents=True)
    (tree / 'interventions').mkdir()
    shutil.copyfile(source, tree / 'src' / source.name)
    shutil.copyfile(found, tree / 'interventions' / found.name)
    result = subprocess.run([str(TOOL), 'src' + chr(92) + source.name], cwd=tree, capture_output=True, text=True)
    if result.returncode:
        raise ValueError('The overlay tool refused %s: %s' % (found.name, result.stdout + result.stderr))
    return tree / 'build' / 'overlay' / 'src' / source.name
