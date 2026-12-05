#!/usr/bin/env python3
"""Grafo de chamadas a partir do C++ gerado pelo ReXGlue.
Uso: callgraph.py <generated_dir> callers <func> [profundidade]
     callgraph.py <generated_dir> callees <func>"""
import re, sys, glob, os, pickle, tempfile, hashlib
gd = sys.argv[1]
cache = os.path.join(tempfile.gettempdir(), 'cg_' + hashlib.md5(os.path.abspath(gd).encode()).hexdigest() + '.pkl')
if os.path.exists(cache):
    calls = pickle.load(open(cache, 'rb'))
else:
    calls = {}
    fre = re.compile(r'^DEFINE_REX_FUNC\((\w+)\)')
    cre = re.compile(r'\b((?:sub|__imp__)\w*|[A-Za-z_]\w*)\(ctx, base\)')
    for f in glob.glob(os.path.join(gd, '*_recomp.*.cpp')):
        cur = None
        for line in open(f, errors='replace'):
            m = fre.match(line)
            if m: cur = m.group(1); calls.setdefault(cur, set()); continue
            if cur:
                for c in cre.findall(line):
                    if c != cur and not c.startswith('REX_'): calls[cur].add(c)
    pickle.dump(calls, open(cache, 'wb'))
callers = {}
for f, cs in calls.items():
    for c in cs: callers.setdefault(c, set()).add(f)
mode, fn = sys.argv[2], sys.argv[3]
if mode == 'callees':
    print('\n'.join(sorted(calls.get(fn, []))))
else:
    depth = int(sys.argv[4]) if len(sys.argv) > 4 else 3
    def walk(f, d, seen):
        for c in sorted(callers.get(f, [])):
            print('  ' * d + c)
            if d < depth and c not in seen: walk(c, d + 1, seen | {c})
    print(fn); walk(fn, 1, {fn})
