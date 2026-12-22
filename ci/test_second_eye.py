"""Both eyes are captured, the game keeps drawing without focus, and the phone says why it is black."""
import json
import re
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
game = (ROOT / 'src/GameEventHandler.cpp').read_text()
phone = (ROOT / 'src/NativePhone.cpp').read_text()

# The first pass presents through the plugin. The game presents the second one, so each of the two
# SceneUpdate branches must also capture before handing over, or a stereo pair never completes.
scene = game[game.index('    void SceneUpdate(void *a) {'):game.index('static bool DoFrameCounterBugFix')]
handover = re.findall(r'\} else \{\s*//[^\n]*\s*if \(in_second_eye\.load\(\)\)\s*nativephone::capture\([^;]*renderLeft, pairHead\);\s*orig_SceneUpdate\(a\);', scene)
assert len(handover) == 2 and scene.count('nativephone::capture(') == 4
draw = game[game.index('    void DrawCallHook('):game.index('auto orig_PlayerCameraUpdate')]
steps = ['in_draw_call.store(1)', 'orig_DrawCallHook(t, mode)', 'renderLeft = !renderLeft', 'in_draw_call.store(0)',
         'in_second_eye.store(true)', 'orig_DrawCallHook(t, mode)', 'in_second_eye.store(false)']
at = 0
for step in steps:
    at = draw.index(step, at) + len(step)

loaded = game[game.index('void GameEventHandler::onDataLoaded'):]
assert loaded.index('nativephone::start();') < loaded.index('if (nativephone::running())') < loaded.index('"bAlwaysActive:General"')

# An applied resolution is written again when the game quits, after the server has stopped.
hooks = (ROOT / 'src/Hooks.cpp').read_text()
assert hooks.index('nativephone::stop();') < hooks.index('nativephone::saveOnQuit();')
assert phone.index('applyPrefs(w,h,effects,independent);') < phone.index('p.w=w;p.h=h;')

function = re.search(r'function waitingText\(.*\}\n', phone)[0]
cases = [[0, False, ''], [1, False, 'The game renders 1470x956'], [1, True, ''], [2, False, ''], [0, True, '']]
out = json.loads(subprocess.run(['node', '-e', function + f'console.log(JSON.stringify({json.dumps(cases)}.map(c=>waitingText(...c))))'],
                                check=True, capture_output=True, text=True).stdout)
assert 'Start headset' in out[0] and '1470x956' in out[1] and out[2:] == ['', '', ''], out
print('Second eye, focus, resolution and waiting message checks passed')
