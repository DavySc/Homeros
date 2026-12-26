import json, sys
for f in sys.argv[1:]:
    d = json.load(open(f, errors='surrogateescape'))
    for k in ('fixed','broken','both','err'):
        for x in d[k]:
            if k=='both' and x['known'] and x['pr']['lines']==x['base']['lines']: continue
            print(f, k, 'known' if x['known'] else 'UNKNOWN', json.dumps(x['case']['text']), ' '.join(x['case']['keys']))
            print('   nvim', ascii(x['nvim'].get('lines')), x['nvim'].get('cursor')); print('   pr  ', ascii(x['pr']['lines']), x['pr']['cursor'], x['pr'].get('error','')); print('   base', ascii(x['base']['lines']), x['base']['cursor'])
