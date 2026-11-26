import os
import re
import subprocess

from test_huffman import DECOMP, msvc400

SIZES = {
    'Entity': 0x1c0,
    'Racer': 0x32c,
    'Rider': 0x208,
    'RacerSpec': 0x204,
    'RiderStats': 0x40,
    'TrafficVehicle': 0x210,
    'HazardActor': 0x468,
    'TrafficLight': 0x108,
    'TrafficLightSet': 0x114,
    'TileHazard': 0x10,
    'SceneryList': 0x54,
    'RoadTile': 0x164,
    'RingSegment': 0x2f8,
    'RenderBucket': 0x90,
    'TileView': 0x104,
    'RenderSlot': 0x224,
    'RenderContext': 0x28,
    'QuadQueueNode': 0x40,
    'RenderNode': 0xa8,
    'EdgeBlock': 0x38,
    'ShapeFrame': 0x1c,
    'AnimShape': 0x38,
    'AnimCel': 0x1c,
    'AnimGroup': 0x2c,
    'AnimEntry': 0x10,
    'SpriteState': 0x18,
    'RenderDataPair': 0x8,
    'RenderDataTriple': 0xc,
    'PoolNode': 0xa8,
    'LaneRecord': 0x14,
    'LaneChunk': 0x24,
    'ShoulderRecord': 0x24,
    'ShoulderChunk': 0x34,
    'PathChunk': 0x14,
    'SceneryChunk': 0x18,
    'HazardChunk': 0x18,
    'ResidencyRecord': 0xc,
    'ResidencyChunk': 0x24,
    'EventRecord': 0xc,
    'EventChunk': 0x20,
    'StripRange': 0x8,
    'HillRecord': 0x4c,
    'HillChunk': 0x60,
    'MountainRecord': 0x10,
    'TileTypeChunk': 0x28,
    'PathState': 0xc,
    'LaneState': 0x1c,
    'ShoulderState': 0x24,
    'EventState': 0x14,
    'ResidencyState': 0x14,
    'SceneryState': 0x30,
    'TileTypeState': 0x104,
    'HazardState': 0x28,
    'StripChannel': 0x1f4,
    'TileStrip': 0x410,
    'ForkSnapshot': 0x414,
    'CourseSegment': 0x34,
    'TileNode': 0x20,
    'RacerDamagePacket': 0x18,
    'NodChunk': 0x14,
    'SegmentChunk': 0x44,
    'ForkMessage': 0x18,
    'MidiSong': 0x8,
    'PglcLayout': 0x8,
    'PglcResource': 0x1c,
    'HazardVoiceCue': 0xc,
    'ResourceEntry': 0x20,
    'ResourceDirectory': 0x30,
    'ArchiveImage': 0x20,
    'ArchiveSlot': 0x3c,
    'IndexedArchive': 0x28,
    'NetworkTables': 0xc90,
    'RacerTable': 0x80,
    'DecodeContext': 0x20,
    'SessionSlot': 0x20,
    'ChatMessage': 0x2,
    'RiderInfoMessage': 0x18,
    'TrackVotePacket': 0x6,
    'RiderStatusPacket': 0x28,
    'RosterPacket': 0x39,
}

# Records defined in the one unit that uses them: (source, record), read into the probe with their packing.
LOCAL_RECORDS = [('CAMSCROLL.C', 'ForkMessage')]

HEADERS = ['RECORDS.H', 'RENDERREC.H', 'ANIMREC.H', 'SPRITESTATE.H', 'POOLNODE.H', 'LANEREC.H', 'EVENTREC.H', 'TRACKREC.H',
           'TILENODE.H', 'DAMAGEPACKET.H', 'DISPLIST.H', 'MIDI.H',
           'RENDERNODE.H', 'HAZARDANIM.H', 'ARCHIVE.H', 'RACEWIRE.H', 'DECODECTX.H', 'SESSIONMSG.H', 'TRACKVOTE.H', 'RIDERSTATUS.H', 'ROSTERPACKET.H']

FIELD = re.compile(r'^\s*[A-Za-z_][\w ]*?[\s*]+([A-Za-z_]\w*)\s*(?:\[[^\]]*\])*\s*;\s*/\*\s*(0x[0-9a-fA-F]+)(?:[,.][^*]*)?\s*\*/')
FUNCTION_FIELD = re.compile(r'^\s*[A-Za-z_][\w ]*?\(\s*(?:__\w+\s+)?\*\s*([A-Za-z_]\w*)\s*\)\s*\([^)]*\)\s*;\s*/\*\s*(0x[0-9a-fA-F]+)(?:[,.][^*]*)?\s*\*/')


def match_field(line):
    return FIELD.match(line) or FUNCTION_FIELD.match(line)


def layout(text):
    macros = {}
    for m in re.finditer(r'^#define (\w+) \\\n((?:.*\\\n)*.*\n)', text, re.M):
        macros[m.group(1)] = [f.groups() for f in map(match_field, m.group(2).splitlines()) if f]
    records = {}
    for m in re.finditer(r'^struct (\w+) \{\n(.*?)^\};', text, re.M | re.S):
        fields = []
        for line in m.group(2).splitlines():
            if line.strip() in macros:
                fields += macros[line.strip()]
            else:
                f = match_field(line)
                if f:
                    fields.append(f.groups())
        records[m.group(1)] = [(name, int(off, 16)) for name, off in fields]
    return records


def main():
    tools = msvc400()
    env = os.environ.copy()
    env.update(INCLUDE=str(tools / 'include'), LIB=str(tools / 'lib'))
    env['PATH'] = str(tools / 'bin') + os.pathsep + env['PATH']
    out = DECOMP / 'build/record-tests'
    out.mkdir(parents=True, exist_ok=True)

    records = {}
    for header in HEADERS:
        records.update(layout((DECOMP / 'src' / header).read_text().replace('\r\n', '\n')))
    local = []
    for source, name in LOCAL_RECORDS:
        text = (DECOMP / 'src' / source).read_text().replace('\r\n', '\n')
        block = re.search(r'^#pragma pack\(push, 1\)\nstruct %s \{\n.*?^\};\n#pragma pack\(pop\)\n' % name, text, re.M | re.S).group(0)
        records.update(layout(block))
        local.append(block)
    assert set(records) == set(SIZES), sorted(records)
    lines = ['#define RR_DISPLAY_RECORDS', '#include <windows.h>', '#include <stdio.h>', '#include <stddef.h>']
    lines += ['#include "%s"' % header for header in HEADERS]
    lines += local
    lines += ['int main(void)', '{']
    for name, fields in records.items():
        lines.append('    printf("%s size %%u\\n", (unsigned)sizeof(struct %s));' % (name, name))
        for field, _ in fields:
            lines.append('    printf("%s %s %%u\\n", (unsigned)offsetof(struct %s, %s));' % (name, field, name, field))
    lines += ['    return 0;', '}', '']
    probe = out / 'RECORDPROBE.C'
    probe.write_text('\n'.join(lines))
    subprocess.run([str(tools / 'bin/cl.exe'), '-nologo', '-W3', '-I' + str(DECOMP / 'src'),
                    '-Fe' + str(out / 'RECORDPROBE.exe'), str(probe)], cwd=out, env=env, check=True)
    report = subprocess.run([str(out / 'RECORDPROBE.exe')], cwd=out, check=True, capture_output=True,
                            text=True, timeout=60).stdout

    seen = {}
    for line in report.splitlines():
        record, field, value = line.split()
        seen[record, field] = int(value)
    failures = []
    for name, size in SIZES.items():
        if seen[name, 'size'] != size:
            failures.append('%s is 0x%x bytes, expected 0x%x' % (name, seen[name, 'size'], size))
        for field, offset in records[name]:
            if seen[name, field] != offset:
                failures.append('%s.%s is at 0x%x, its comment says 0x%x' % (name, field, seen[name, field], offset))
    assert not failures, '\n'.join(failures)
    print('%d records, %d fields at their annotated offsets' % (len(records), sum(map(len, records.values()))))


if __name__ == '__main__':
    main()
