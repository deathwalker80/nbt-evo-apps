#!/usr/bin/env python3
"""
engine_plus.cpp is assembled from the parts in parti/ (a_top ... h_main): run this after changing a part, then
make.py (layout.h) and build/build.sh.  Usage: python3 apps/EnginePlus/assemble.py
"""
import os

QUI = os.path.dirname(os.path.abspath(__file__))
PARTS = ['parti/a_top.inc', 'parti/b_log_file.inc', 'parti/c_screen.inc', 'parti/d_math.inc', 'parti/e_cds.inc',
         'parti/g_dividi.inc', 'parti/h_main.inc']
out = ''.join(open(os.path.join(QUI, x)).read().rstrip('\n') + '\n\n' for x in PARTS)
out = out.replace("const int kSconosciuta = -99999;\n", "").replace("u32 g_eventiStat[kNumProprieta];\n", "")
out = out.replace('''int g_pagina = PAG_MOTORE;
int g_tema = 0;
''', '''int g_pagina = PAG_MOTORE;
''').replace('''volatile bool g_finito = false;
''', '''volatile bool g_finito = false;
int g_tema = 0;                        // 0 = MID/GREEN, 1 = SPORT
''', 1)
open(os.path.join(QUI, 'engine_plus.cpp'), 'w').write(out.rstrip('\n') + '\n')
