"""First-person body: settings file, address table and headset pitch, without the game."""
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / 'src/firstperson'
INI = ROOT / 'dist/Data/SKSE/Plugins/PhoneVR-first-person.ini'
HEADERS = ''.join(f'#include <{h}>\n' for h in (
    'algorithm', 'array', 'cassert', 'charconv', 'cmath', 'cstdint', 'fstream', 'iostream', 'sstream', 'string', 'string_view'))

TEST = HEADERS + r'''
#include "Port.cpp"
#include "Sites.h"
Port::Config read(const std::string& text) { std::istringstream in(text); Port::Config c; c.Load(in); return c; }
int main(int, char** argv) {
    // Headset defaults without any file
    auto none = read("");
    assert(none.General().bEnableBody && !none.General().bEnableHead && !none.General().bEnableHeadHorse);
    assert(none.Headset().bSteadyCamera && !none.FOV().bEnableOverride);
    assert(none.Events().bHorse && !none.Events().bKillmove && !none.Events().bRagdoll && !none.Events().bDeath);
    assert(none.NearDistance().fPitchThreshold == -40 && none.Camera().fFirstPersonPosY == 8);
    // Values, CRLF, spaces, comments, section scoping
    auto c = read("[Camera]\r\nfFirstPersonPosY = 12.5\r\n; fHorsePosY=1\r\n[Events]\r\nbKillmove=1\r\nbHorse=0\r\nfHorsePosY=3\r\n");
    assert(c.Camera().fFirstPersonPosY == 12.5f && c.Camera().fHorsePosY == 19 && c.Events().bKillmove && !c.Events().bHorse);
    // The same key exists in several sections
    c = read("[FOV]\nfHorse=95\nbEnableOverride=1\n");
    assert(c.FOV().fHorse == 95 && c.NearDistance().fHorse == 13 && c.NearDistance().bEnableOverride && c.FOV().bEnableOverride);
    // Rejected: range, garbage, non-finite, trailing text, unknown, broken lines
    c = read("[NearDistance]\nfFirstPerson=0\nfSitting=abc\nfHorse=nan\nfCrafting=5x\nfDeath=inf\nfNope=1\n[Events\nbHorse=2\n=\n[]\n[General]\nbEnableBody=yes\n");
    assert(c.NearDistance().fFirstPerson == 4 && c.NearDistance().fSitting == 10 && c.NearDistance().fHorse == 13 && c.NearDistance().fCrafting == 4 && c.NearDistance().fDeath == 4);
    assert(c.Events().bHorse && c.General().bEnableBody);
    // The shipped file loads; its values are compared with the defaults below
    std::ifstream file(argv[1]); assert(file); Port::Config shipped; shipped.Load(file);
    assert(shipped.General().bEnableBody && shipped.NearDistance().fSitting == 10 && shipped.Camera().fHorsePosY == 19);
    // Pitch: level, 60 up, 60 down, and a pure yaw or roll changes nothing
    const float s = std::sin(3.14159265f / 6), k = std::cos(3.14159265f / 6);
    const auto near = [](float a, float b) { return std::abs(a - b) < .01f; };
    assert(near(Port::PitchOf({1,0,0,0}), 0) && near(Port::PitchOf({k,s,0,0}), 60) && near(Port::PitchOf({k,-s,0,0}), -60));
    assert(near(Port::PitchOf({k,0,s,0}), 0) && near(Port::PitchOf({k,0,0,s}), 0));
    // Address table
    using namespace firstperson;
    for (const auto& t : tables) for (std::size_t i = 0; i < kSites; ++i)
        assert(t.sites[i].id || (i == kHorse2 && t.version[1] == 5));
    const std::uint8_t good[]{0xFF,0x90,0x88}, sib[]{0xFF,0x94,0x24}, ours[]{0xFF,0x15,0}, rel[]{0xE8,1,2}, nop[]{0x90,0x90,0x90};
    const auto& t = tables[2];
    assert(matches(t.sites[kCellGet3D], good) && !matches(t.sites[kCellGet3D], sib) && !matches(t.sites[kCellGet3D], ours));
    assert(matches(t.sites[kCamera], rel) && !matches(t.sites[kCamera], nop) && !matches(t.sites[kNearIndoors], rel));
    if (argv[2]) for (std::size_t i = 0; i < kSites; ++i) { const auto& x = t.sites[i]; std::cout << siteNames[i] << ' ' << x.id << ' ' << x.offset << ' ' << int(x.size) << ' ' << int(x.expected[0]) << ' ' << int(x.expected[1]) << ' ' << int(x.expected[2]) << '\n'; }
}
'''

with tempfile.TemporaryDirectory() as tmp:
    source, binary = Path(tmp) / 't.cpp', Path(tmp) / 't'
    source.write_text(TEST)
    subprocess.run(['c++', '-std=c++20', '-Wall', '-Wextra', '-Wno-unknown-pragmas', '-I', str(SRC), str(source), '-o', str(binary)], check=True)
    subprocess.run([str(binary), str(INI)], check=True)

# The shipped file states exactly the built-in defaults.
section, shipped = None, {}
for line in INI.read_text().splitlines():
    if match := re.match(r'\[(.+)\]', line):
        section = match[1]
    elif match := re.match(r'(\w+)=(\S+)', line):
        shipped[section, match[1]] = float(match[2])
number = lambda v: {'true': 1.0, 'false': 0.0}.get(v) if v in ('true', 'false') else float(v.rstrip('f'))
builtin = {(a, b): number(v) for a, b, v in re.findall(r'\{ "(\w+)", "(\w+)", &[\w.]+, ([-\w.]+)', (SRC / 'Port.cpp').read_text())}
assert len(builtin) > 140 and builtin == shipped, set(builtin.items()) ^ set(shipped.items())

# Ported files keep their licence notice, and the licence itself is there.
assert 'Mozilla Public License Version 2.0' in (SRC / 'LICENSE').read_text()
for path in SRC.glob('*.[ch]*'):
    if path.name != 'Install.h':
        assert 'Mozilla Public' in path.read_text()[:300], path.name

# Off unless asked for, never next to the original mod, and everything is checked before the first write.
install = (SRC / 'Install.cpp').read_text()
body = install[install.index('	void install()'):]
order = [body.index(s) for s in ('PhoneVR-first-person.enable', 'ImprovedCameraSE.dll', 'matches(site', 'DetourAttach', 'Call<UpdateSwitchPOV')]
assert order == sorted(order)
handler = (ROOT / 'src/GameEventHandler.cpp').read_text()
assert handler.count('if (patched) firstperson::install();') == 1
# Same game versions as the stereo hooks
versions = {tuple(map(int, v)) for v in re.findall(r'version == REL::Version\((\d+), (\d+), (\d+), (\d+)\)', handler)}
assert versions == {tuple(map(int, v)) for v in re.findall(r'table\(\{ (\d+), (\d+), (\d+), (\d+) \}', (SRC / 'Sites.h').read_text())}
print('First-person body checks passed')
