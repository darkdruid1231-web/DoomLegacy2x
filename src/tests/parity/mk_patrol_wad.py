#!/usr/bin/env python3
"""Build a PWAD whose E1M1 runs an FS script that patrols a monster along path nodes.

usage: mk_patrol_wad.py <DOOM1.WAD> <node_mobjtype> <out.wad>

The map geometry is E1M1 from the shareware IWAD (only the player start is kept in THINGS).
The FS script spawns a zombieman and two MT_NODE things, links them with setnodenext, and
prints a line each time a node script fires.  <node_mobjtype> differs between engines
(1x MT_NODE=147, 2x MT_NODE=148), see task "FS mobj type numbers".
Scripts register when execution reaches them, so the script blocks come first (1x t_spec.c:338).
"""
import struct, sys

iwad, node, out = sys.argv[1], int(sys.argv[2]), sys.argv[3]
d = open(iwad, 'rb').read()
n, off = struct.unpack('<ii', d[4:12])
L = []
for i in range(n):
    p, s, nm = struct.unpack('<ii8s', d[off + 16 * i:off + 16 * i + 16])
    L.append((nm.rstrip(b'\0').decode(), p, s))
i = [x[0] for x in L].index('E1M1')

info = """[level info]
levelname = FS patrol test
[scripts]
script 1
{
  print("weapons: owned1=", playerweapon(0,1), " owned3=", playerweapon(0,3), " selected=", playerselwep(0), "\\n");
  playerweapon(0, 3, 1);
  playerselwep(0, 3);
  print("after give: owned3=", playerweapon(0,3), "\\n");
  print("TOUCH n1 t=", clocktic(), "\\n");
}
script 2
{
  print("TOUCH n2 t=", clocktic(), "\\n");
}
mobj mon, n1, n2;
mon = spawn(1, 3056, -3584, 0);
n1 = spawn(%d, 3008, -3520, 0);
n2 = spawn(%d, 3136, -3408, 0);
setnodenext(n1, n2);
setnodenext(n2, n1);
setnodewait(n2, 70);
setnodescript(n1, 1);
setnodescript(n2, 2);
print("spawned mon, nodes\\n");
objtarget(mon, n1);
""" % (node, node)

lumps = [('E1M1', info.encode())]
for k in range(1, 11):
    nm, p, s = L[i + k]
    data = d[p:p + s]
    if nm == 'THINGS':
        t = [struct.unpack('<hhhhh', data[10 * j:10 * j + 10]) for j in range(s // 10)]
        data = b''.join(struct.pack('<hhhhh', *x) for x in t if x[3] == 1)  # player 1 start only
    lumps.append((nm, data))

body, dirs, pos = b'', [], 12
for nm, data in lumps:
    dirs.append((pos, len(data), nm))
    body += data
    pos += len(data)
dd = b''.join(struct.pack('<ii8s', p, s, nm.encode().ljust(8, b'\0')) for p, s, nm in dirs)
open(out, 'wb').write(b'PWAD' + struct.pack('<ii', len(lumps), pos) + body + dd)
