# Mutation test of QuestMarkersLogic.h (2026-12-12): do the unit tests notice a broken line?
# Every line with an operator gets one mutant (== -> !=, < -> <=, && -> ||, true -> false, + -> -, ...). All mutants
# are compiled into ONE exe (build/mutation), chosen at run time by the environment variable QM_MUT - Bitdefender
# removes a fresh exe built every two seconds. A mutant that passes all checks "survived": either the tests miss that
# line, or the change makes no difference (equivalent mutant). Run: python tests/mutation.py  (about 1 minute)
import re, subprocess, sys, os, shutil
SRC = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/')
W = SRC + '/build/mutation'
VC = r'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars32.bat'
os.makedirs(W + '/tests', exist_ok=True)
shutil.copy(SRC + '/tests/QuestMarkersLogicTest.cpp', W + '/tests/QuestMarkersLogicTest.cpp')
orig = open(SRC + '/QuestMarkersLogic.h', encoding='utf-8').read().replace('\r\n', '\n')
ops = [(' == ', ' != '), (' != ', ' == '), (' <= ', ' < '), (' >= ', ' > '), (' < ', ' <= '), (' > ', ' >= '),
       (' && ', ' || '), (' || ', ' && '), ('true', 'false'), ('false', 'true'), (' + ', ' - '), (' - ', ' + ')]
lines = orig.split('\n')
out = list(lines)
mutants = []   # (id, line, func, op, text)
skipped = []
func = '?'; depth = 0
def wrap(cond_o, cond_m, n):
    return '(qml_mut() == %d ? (%s) : (%s))' % (n, cond_m, cond_o)
for i, l in enumerate(lines):
    m = re.match(r'inline .*?\b(\w+)\(', l)
    if m: func = m.group(1)
    st = l.strip()
    if depth > 0 and st and not st.startswith('//') and not st.startswith('#'):
        code = l.split('//')[0].rstrip()
        hit = None
        for a, b in ops:
            if a.strip() in ('true', 'false'):
                if re.search(r'\b%s\b' % a, code): hit = (a, b); break
            elif a in code: hit = (a, b); break
        if hit:
            a, b = hit
            def mut(t):
                return re.sub(r'\b%s\b' % a, b, t, count=1) if a in ('true', 'false') else t.replace(a, b, 1)
            n = len(mutants) + 1
            ind = code[:len(code) - len(code.lstrip())]
            c = code.strip()
            new = None
            mm = re.fullmatch(r'(if|else if|while) \((.*)\)', c)
            if mm and mm.group(2).count('(') == mm.group(2).count(')'):
                new = '%s%s (%s)' % (ind, mm.group(1), wrap(mm.group(2), mut(mm.group(2)), n))
            mm2 = re.fullmatch(r'return (.*);', c)
            if not new and mm2:
                new = '%sreturn %s;' % (ind, wrap(mm2.group(1), mut(mm2.group(1)), n))
            mm3 = re.fullmatch(r'for \(([^;]*); ([^;]*); (.*)\)', c)
            if not new and mm3 and a in mm3.group(2):
                new = '%sfor (%s; %s; %s)' % (ind, mm3.group(1), wrap(mm3.group(2), mut(mm3.group(2)), n), mm3.group(3))
            mm4 = re.fullmatch(r'([\w:<>,\* ]+ )?(\w+(\[\w+\])?) ([+\-]?=) (.*);', c)
            if not new and mm4 and a in mm4.group(5):
                new = '%s%s%s %s %s;' % (ind, mm4.group(1) or '', mm4.group(2), mm4.group(4), wrap(mm4.group(5), mut(mm4.group(5)), n))
            if new:
                out[i] = new
                mutants.append((n, i + 1, func, a.strip(), st))
            else:
                skipped.append((i + 1, func, st))
    depth += l.count('{') - l.count('}')
def build():
    hdr = '\n'.join(out)
    hdr = hdr.replace('namespace qml\n{', 'namespace qml\n{ inline int qml_mut() { static int s_m = std::getenv("QM_MUT") ? std::atoi(std::getenv("QM_MUT")) : 0; return s_m; }', 1)
    open(W + '/QuestMarkersLogic.h', 'w', encoding='utf-8').write(hdr)
    bat = W + '/b.bat'
    open(bat, 'w').write('@call "%s" >nul\r\ncd /d "%s"\r\nchcp 65001 >nul\r\nset VSLANG=1033\r\ncl /nologo /EHsc /O1 /utf-8 /std:c++17 /w tests\\QuestMarkersLogicTest.cpp /Fe:QuestMarkersLogicTest.exe >cl.txt 2>&1\r\n' % (VC, W.replace('/', '\\')))
    if os.path.exists(W + '/QuestMarkersLogicTest.exe'): os.remove(W + '/QuestMarkersLogicTest.exe')
    subprocess.run(['cmd', '/c', bat.replace('/', '\\')], capture_output=True)
    return os.path.exists(W + '/QuestMarkersLogicTest.exe')
# header line numbers shift by 1 (#include) + 5 (qml_mut) after the namespace line
nsline = lines.index('namespace qml') + 1  # 1-based line of 'namespace qml'
def hdr_to_src(h):
    return h
for attempt in range(30):
    if build(): break
    txt = open(W + '/cl.txt', errors='replace').read()
    bad = set(int(x) for x in re.findall(r'QuestMarkersLogic\.h\((\d+)\)', txt))
    bad = set(hdr_to_src(h) for h in bad)
    drop = [m for m in mutants if m[1] in bad]
    if not drop:
        print('BUILD FAILED, cannot map errors'); print(txt[-2000:]); sys.exit(1)
    for m in drop:
        out[m[1] - 1] = lines[m[1] - 1]
        mutants.remove(m)
        skipped.append((m[1], m[2], m[4] + '  (mutant does not compile)'))
else:
    print('BUILD FAILED'); sys.exit(1)
exe = W + '/QuestMarkersLogicTest.exe'
def run(n):
    env = dict(os.environ, QM_MUT=str(n))
    try:
        r = subprocess.run([exe], capture_output=True, text=True, timeout=20, env=env)
    except subprocess.TimeoutExpired:
        return 'timeout', ''
    lines_ = r.stdout.strip().splitlines()
    return r.returncode, lines_[-1] if lines_ else ''
print('BASELINE', run(0)); print('MUTANTS', len(mutants), 'SKIPPED lines', len(skipped)); sys.stdout.flush()
surv = []
for n, ln, f, op, txt in mutants:
    rc, last = run(n)
    if rc == 0:
        surv.append(n); print('SURVIVED #%d line %d %s [%s]: %s' % (n, ln, f, op, txt))
print('RESULT killed %d survived %d of %d' % (len(mutants) - len(surv), len(surv), len(mutants)))
for s in skipped: print('SKIP line %d %s: %s' % s)
