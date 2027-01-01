import sys, base64
n = 0
for l in sys.stdin:
    h, _, b = l.rstrip('\n').partition(' ')
    assert base64.b64encode(bytes.fromhex(h)).decode().rstrip('=') == b, l
    n += 1
print(n, 'cases equal Python\'s base64 without its padding')
