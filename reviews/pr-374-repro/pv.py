"""what preview() makes of statements: pv.py KIND(0|p|o|d) STATEMENT... ; prints its answer and the SELECT"""
import subprocess, sys
drv = 'build/san/test_sql'
def preview(kind, qs):
    p = subprocess.run([drv, 'preview', kind], input=b''.join(('%s\0\0' % q).encode() for q in qs), capture_output=True)
    out = p.stdout.decode().split('\0')
    return [(int(o.partition(' ')[0]), o.partition(' ')[2]) for o in out[:len(qs)]]
if __name__ == '__main__':
    for q, (r, s) in zip(sys.argv[2:], preview(sys.argv[1], sys.argv[2:])): print('---', q, '\n', r, s)
