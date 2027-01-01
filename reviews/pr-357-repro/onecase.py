# onecase.py RECORDING N OUT: case N (as the driver counts) alone
import sys
cs = open(sys.argv[1], encoding='utf-8').read().split('E\n')
open(sys.argv[3], 'w', encoding='utf-8').write(cs[int(sys.argv[2])] + 'E\n')
