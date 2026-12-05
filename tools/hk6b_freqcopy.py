#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Steven Moreno (HK6B)

import argparse, struct, time
from rfoundry_debug import DebugLink
p=argparse.ArgumentParser(); p.add_argument('op', choices=['scan','status','cancel']); p.add_argument('--port',default='COM3'); a=p.parse_args()
names=['IDLE','TUNE','SETTLE','FOUND','EMPTY','CANCELLED','ERROR','REJECTED','PAUSED']
def status(link):
    _,b=link.request(0x28,b'\x00'); state,locked,gen,hz,best,rssi,noise,visited=struct.unpack('<BBIIIhBH',b)
    return state,locked,gen,hz,best,rssi,noise,visited
def show(s):
    state,locked,gen,hz,best,rssi,noise,visited=s
    print(f'STATE={names[state]} LOCK={locked} GEN={gen} HZ={hz} BEST_HZ={best} RSSI={rssi} NOISE={noise} VISITED={visited}',flush=True)
with DebugLink(a.port,timeout=5) as link:
    s=status(link)
    if a.op=='status': show(s)
    elif a.op=='cancel': link.request(0x28,b'\x02'); time.sleep(.1); show(status(link))
    else:
        if s[1]: raise SystemExit('Receiver already locked; cancel or inspect first.')
        gen=s[2]; link.request(0x28,b'\x01'); deadline=time.monotonic()+12
        try:
            while time.monotonic()<deadline:
                s=status(link); show(s)
                if s[2]!=gen and s[0] in (3,4,5,6,7) and not s[1]: break
                if s[2]!=gen and s[0]==6 and s[1]: raise RuntimeError('Restore failed: restart radio manually, do not transmit')
                time.sleep(.15)
            else: raise TimeoutError('Sweep did not finish')
        finally:
            if status(link)[1]: link.request(0x28,b'\x02')
