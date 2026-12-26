# usage: tok.py REPO OUT rows cols token... : one case with these tokens, recorded from Neovim by REPO's recorder
import sys, importlib.util
repo, out, rows, cols = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
spec = importlib.util.spec_from_file_location('tcs', repo + '/tests/test_core_screens.py'); m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
c = {'rows': rows, 'cols': cols, 'files': [''.join('line %d of the file with some words in it to wrap around when narrow\n' % i for i in range(1, 121))], 'tokens': sys.argv[5:]}
s = m.run_nvim(c); c['screens'], c['marks'] = s['screens'], s['marks']
if 'tokens' in c and hasattr(m, 'LUA') and 'break end' in m.LUA: del c['tokens'][len(c['marks']) - 1:]
for i in s['nop']: c['tokens'][i - 1] = 'nop'
m.write_cases(out, [c]); print(c['tokens'])
