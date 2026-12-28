"""what flow() makes of a query: fl.py KIND(0|p|o|d) QUERY [WHY]; prints the count of steps and the query sent"""
import subprocess, sys
drv = 'build/san/test_sql'
def flow(kind, q, why=''):
    p = subprocess.run([drv, 'flow', kind], input=('%s\0%s\0' % (q, why)).encode(), capture_output=True)
    out = p.stdout.decode().split('\0')[0]
    n, _, made = out.partition(' ')
    return int(n) if n else -1, made, p.stderr.decode()
if __name__ == '__main__':
    n, made, err = flow(sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else '')
    print(n); print(made); print(err[:2000])
