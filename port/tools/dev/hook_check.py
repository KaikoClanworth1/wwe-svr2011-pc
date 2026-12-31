"""Every game function hooked in port/src at a commit, and those hooked in more than one file: the linker refuses such a build.

Reads hooks written by a macro as well (frame_rate.cpp's SVR2011_LOST_TRACE hid one from a plain grep: m16's first link, 27 Dec 2026).
The names of d3d_trace_hooks.cpp are left out: that file is never built together with the others that have them.

    python port/tools/dev/hook_check.py [commit, default HEAD]        exit code 1: a function is hooked twice
"""
import collections
import re
import subprocess
import sys


def git(*args):
    return subprocess.run(['git', *args], capture_output=True, check=True).stdout.decode('utf8', 'replace')


def main():
    rev = sys.argv[1] if len(sys.argv) > 1 else 'HEAD'
    top = git('rev-parse', '--show-toplevel').strip()
    at = collections.defaultdict(list)
    for f in git('-C', top, 'ls-tree', '-r', '--name-only', rev, 'port/src').splitlines():
        if not f.endswith(('.cpp', '.h', '.inc')) or f.endswith('/d3d_trace_hooks.cpp'):
            continue
        text = re.sub(r'//[^\n]*', '', git('-C', top, 'show', '%s:%s' % (rev, f)))
        text = re.sub(r'\\\r?\n', ' ', text)
        macros = {m[1] for m in re.finditer(r'^#define (\w+)\([^)]*\)(.*)$', text, re.M) if 'REX_HOOK' in m[2]}
        for m in re.finditer(r'^\s*(\w+)\(\s*(sub_[0-9A-F]{8})\b', text, re.M):
            if m[1].startswith('REX_HOOK') or m[1] in macros:
                at[m[2]].append(f)
    twice = {n: fs for n, fs in at.items() if len(fs) > 1}
    print('%s: %d functions hooked, %d of them twice' % (rev, len(at), len(twice)))
    for n, fs in sorted(twice.items()):
        print('  %s: %s' % (n, ', '.join(fs)))
    return 1 if twice else 0


if __name__ == '__main__':
    sys.exit(main())
