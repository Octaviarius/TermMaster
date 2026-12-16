"""Lexical triage only. Run at repository root and redirect stdout to Structure.json."""
import collections
import json
from pathlib import Path
import re

TOKEN = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', re.S)
BRANCH = re.compile(r'\b(if|for|while|catch|case)\b|&&|\|\||\?')
SIGNATURE = re.compile(r'(\w+::[~\w]+)\s*\([^;{}]*\)[^;{}]*$')
functions = []
files = {}
windows = collections.defaultdict(list)
for path in sorted(Path('src').rglob('*.cpp')):
    raw = path.read_text(encoding="utf-8-sig")
    name = path.as_posix()
    lines = raw.splitlines()
    files[name] = len(lines)
    clean = TOKEN.sub(lambda match: ' ' + '\n' * match[0].count('\n'), raw).splitlines()
    for i, line in enumerate(clean):
        if line != '{':
            continue
        signature = SIGNATURE.search(' '.join(clean[max(0, i-14):i]))
        if not signature:
            continue
        depth = 1
        score = 1
        nested = 0
        for j in range(i+1, len(clean)):
            body = clean[j]
            decisions = len(BRANCH.findall(body))
            score += decisions
            nested += decisions * max(1, depth)
            depth += body.count('{') - body.count('}')
            if depth <= 0:
                functions.append(dict(file=name, symbol=signature[1], brace=i+1,
                                      lines=j-i+1, decisionsPlusOne=score, nestingWeighted=nested))
                break
    meaningful = [(i, s.strip()) for i, s in enumerate(lines, 1)
                  if len(s.strip()) > 2 and not s.strip().startswith(('#', '//'))]
    for i in range(len(meaningful)-9):
        key = tuple(s for _, s in meaningful[i:i+10])
        windows[key].append((name, meaningful[i][0]))

duplicates = [v for v in windows.values() if len({s for s, _ in v}) > 1]
print(json.dumps(dict(cppFiles=len(files), physicalLines=sum(files.values()),
                      largest=sorted(files.items(), key=lambda p: -p[1])[:12],
                      matched=len(functions),
                      branchRanking=sorted(functions, key=lambda x: -x['decisionsPlusOne'])[:20],
                      nestedRanking=sorted(functions, key=lambda x: -x['nestingWeighted'])[:12],
                      repeatedWindows=len(duplicates),
                      examples=sorted(duplicates, key=len, reverse=True)[:6]), indent=2))
