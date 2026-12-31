"""SYM row mods -> .svrmod packages: hctp/pack_svrmod.py with SYM's song folder.

    py sym_pack.py <mods folder> <output folder outside git> --rows symworld,symcity,symwinter [--no-music]"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [HERE, TOOLS, os.path.join(TOOLS, 'hctp')]
import pack_svrmod  # noqa: E402

pack_svrmod.MUSIC = '_sym_music'

if __name__ == '__main__':
    sys.exit(pack_svrmod.main(sys.argv[1:]))
