"""Original untimed path diagnostics. No transfer data or external fixtures."""
# SPDX-License-Identifier: Apache-2.0
import hashlib
import io
import tarfile
import struct

K = 1024
M = K*K
edges = (4*K, 64*K, 128*K, 256*K, M, 2*M, 8*M, 64*M)
sizes = sorted({0, 1, K, 3*K, 16*K, 4*M, 16*M} | {x+i for x in edges for i in (-1,0,1)})
pins = ("M","R","R0")
teams = (1,4,10)
seed = b"kolmo/4I/checks/path/v1"

def records(n):
    # Each 8192-byte calibration page carries an advancing counter, a rotating
    # source ID and new noise among the structured channels.
    basis = bytes((i*7 + (i>>4)*11 + i//233) & 255 for i in range(8192))
    out = bytearray()
    for i in range((n+8191)//8192):
        prefix = struct.pack("<IIQ",i,i%113,i*i)
        noise = hashlib.shake_256(seed+prefix).digest(797)
        out.extend(prefix + noise + basis[len(prefix)+len(noise):])
    return bytes(out[:n])

def batch():
    members = []
    for i in range(24):
        prefix = ("part-%02d."%i + ("png","ini","raw","txt")[i%4])
        key = seed + bytes([i])
        n = 113+157*i
        x = [b"[local]\nsensor=12\nsamples=2\n",hashlib.shake_256(key).digest(n),
             ("Report %04d. Section %04d.\n"%(i,i*31)).encode(),bytes([i])+b"\0"*37][i%4]
        members.append((prefix,(x*(1+n//len(x)))[:n]))
    buf = io.BytesIO()
    with tarfile.open(mode='w', fileobj=buf,format=tarfile.USTAR_FORMAT) as tf:
        for name, blob in members:
            info = tarfile.TarInfo("work/"+name)
            info.size = len(blob)
            info.mtime = 1
            tf.addfile(info,io.BytesIO(blob))
    return members,buf.getvalue()

def plan():
    for pin in pins:
        for n in sizes:
            for t in (teams if n in (4*K, M+1, 64*M+1) else (1,)):
                yield pin, 'buffer', str(n), 1, t, n
        for key,blob in batch()[0]:
            yield pin, 'batch', key, 5, 1, len(blob)
        yield pin, 'tar', 'ustar', 5, 1, len(batch()[1])
        for path in ('pipe','file'):
            yield pin,path,'records',1,1,2*M+17
