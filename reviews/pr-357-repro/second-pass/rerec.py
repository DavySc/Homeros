# rerec.py REPO CASEFILE OUT: the one case of CASEFILE recorded again from live nvim with REPO's recorder
import sys, importlib.util
spec = importlib.util.spec_from_file_location('tcs', sys.argv[1] + '/tests/test_core_screens.py')
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
c = {'files': [], 'tokens': []}
for l in open(sys.argv[2], encoding='utf-8').read().split('\n'):
    if l[:2] == 'C ': c['rows'], c['cols'] = map(int, l[2:].split())
    elif l[:2] == 'F ': c['files'].append(bytes.fromhex(l[2:]).decode())
    elif l[:2] == 'T ': c['tokens'].append(l[2:])
s = m.run_nvim(c)
c['screens'], c['marks'] = s['screens'], s['marks']
del c['tokens'][len(c['marks']) - 1:]
for i in s['nop']: c['tokens'][i - 1] = 'nop'
m.write_cases(sys.argv[3], [c])
