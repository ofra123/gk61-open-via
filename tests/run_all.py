"""Runs every test that needs no keyboard. usage: run_all.py <firmware.bin>   (needs gcc, g++ and bash on PATH)"""
import pathlib, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
root = pathlib.Path(__file__).resolve().parent.parent; fw = str(pathlib.Path(sys.argv[1]).resolve()); src = f'-I{root}/firmware/src'
def run(*steps):
    out = ''
    for s in steps:
        r = subprocess.run([str(x) for x in s], cwd=root, capture_output=True, text=True); out += r.stdout + r.stderr
        if r.returncode: return False, out
    return True, out
with tempfile.TemporaryDirectory() as d:
    w = pathlib.Path(d); (w / 'a').mkdir(); (w / 'b').mkdir(); py = [sys.executable, '-I']
    jobs = {
        'firmware file': [[*py, 'tests/check_image.py', fw]],
        'lights': [[*py, 'tests/rgb_test.py', 'gcc', w / 'a']],
        'lights, slow wiring': [[*py, 'tests/rgb_test.py', 'gcc', w / 'b', '-DLIGHT_PROBE', '-DSLOW=1']],
        'keys and layers': [['gcc', '-O2', '-w', src, 'tests/keymap_test.c', 'firmware/src/keymap.c', '-o', w / 'k.exe'], [w / 'k.exe']],
        'VIA and macros': [['gcc', '-O2', '-w', src, 'tests/via_sim_test.c', 'firmware/src/via.c', 'firmware/src/keymap.c', 'firmware/src/macro.c', '-o', w / 'v.exe'], [w / 'v.exe']],
        'key wiring': [['gcc', '-O2', '-w', src, '-Itests', '-include', 'tests/sim_regs.h', 'tests/matrix_test.c', '-o', w / 'm.exe'], [w / 'm.exe']],
        'ghost key guard': [['gcc', '-O2', '-w', src, 'tests/guard_test.c', '-o', w / 'g.exe'], [w / 'g.exe']],
        'flashing tool': [['g++', '-std=c++20', '-O2', 'tool/src/main.cpp', 'tool/src/cdboot.cpp', 'tool/src/via.cpp', 'tests/hid_sim.cpp', '-o', w / 't.exe'], ['bash', 'tests/tool_test.sh', (w / 't.exe').as_posix(), pathlib.Path(fw).as_posix()]],
    }
    with ThreadPoolExecutor(4) as ex: res = dict(zip(jobs, ex.map(lambda j: run(*j), jobs.values())))
for n, (ok, out) in res.items():
    print('PASS' if ok else 'FAIL', n)
    if not ok: print(out[-1500:])
sys.exit(not all(ok for ok, _ in res.values()))
