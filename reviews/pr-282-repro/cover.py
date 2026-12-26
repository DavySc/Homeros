import sys, json, random, re
src=open("tools/conform.py").read().replace("\nmain()","\n#main()"); C=type(sys)("C"); C.__file__="tools/conform.py"; exec(compile(src,"conform","exec"),C.__dict__)
known = json.load(open('tests/conform-known.json'))
new = known[-7:]
tot = wheel = 0; hit = [0]*7; anyhit = 0; splitwheel=0; splitany=0
for seed in (1, 11, 12):
    rm = random.Random(seed * 7919 + 1)
    for _ in range(480):
        c = C.gen_mouse(rm); tot += 1
        ks = ''.join(c['keys'])
        if '<ScrollWheel' not in ks: continue
        wheel += 1
        sp = re.search(r'<C-w>[sv]', ks) is not None
        splitwheel += sp
        h = False
        for i, k in enumerate(new):
            if re.search(k['keys'], ks) and re.search(k.get('text',''), c['text']): hit[i] += 1; h = True; splitany += sp and i==2
        anyhit += h
print('mouse cases', tot, 'with wheel', wheel, 'split+wheel', splitwheel)
for i,k in enumerate(new): print(hit[i], k['why'][:70])
print('any new rule matches', anyhit, '; split+wheel matched by Insert rule', splitany)
