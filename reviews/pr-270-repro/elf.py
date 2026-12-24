# a minimal 64-bit ELF file holding the given sections: elf({name: bytes})
import struct
def elf(secs):
    names = b'\0'; offs = {}
    for k in list(secs) + ['.shstrtab']:
        offs[k] = len(names); names += k.encode() + b'\0'
    secs = dict(secs); secs['.shstrtab'] = names
    body = b''; hdrs = [struct.pack('<IIQQQQIIQQ', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)]
    for k, v in secs.items():
        hdrs.append(struct.pack('<IIQQQQIIQQ', offs[k], 1, 0, 0, 64 + len(body), len(v), 0, 0, 1, 0)); body += v
    shoff = 64 + len(body)
    h = b'\x7fELF\2\1\1' + bytes(9) + struct.pack('<HHIQQQIHHHHHH', 2, 62, 1, 0, 0, shoff, 0, 64, 56, 0, 64, len(hdrs), len(hdrs) - 1)
    return h + body + b''.join(hdrs)
