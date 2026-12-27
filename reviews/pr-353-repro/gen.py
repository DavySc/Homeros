# gen.py N SEED OUT: random r CTRL-V cases (Normal, Visual, counts, ., u) and block A past long columns.
# A code is typed in full, or ended by a key that others follow (feedkeys()'s 'x' can lose a put-back last key).
import json, random, sys
n, seed = int(sys.argv[1]), int(sys.argv[2])
r = random.Random(seed)
W = ['abc', 'é', 'λx', 'x', '\tq', '  ', 'bar baz', '𐐀', '', 'e\u0301', 'ab\tc']
FULL = ['065', '233', '300', '255', '127', '003', '027', '009', '013', '032', '001', 'x41', 'xe9', 'x7f', 'x03', 'x09', 'x0d', 'o101', 'o177', 'o003', 'o011',
        'u00e9', 'u2014', 'u0009', 'u000d', 'u0003', 'u007f', 'ud7ff', 'uffff', 'U0001F600', 'U0010ffff', 'U00000041',
        '<Tab>', '<CR>', '<Esc>', '<C-a>', '<C-v>', 'é', '-', 'z', '<BS>', '<Up>', '<Del>', '<C-c>']
SHORT = ['65', '6', '3', '12', 'x4', 'x', 'o7', 'o', 'u41', 'u', 'U1f600', 'x7', '9', '13', '1']
END = ['l', 'j', 'h', '$', 'w', 'i', 'a', 'p', 'J', '~', 'r']   # r takes the next key
AFTER = ['l', 'j', 'k', 'h', 'x', '.', 'u', '<C-r>', '2.', 'ix<Esc>', 'yl', 'p', '~', 'w', '0', '$']
def ks(s):
    out, i = [], 0
    while i < len(s):
        if s[i] == '<': j = s.index('>', i); out.append(s[i:j+1]); i = j + 1
        else: out.append(s[i]); i += 1
    return out
def code():
    if r.random() < .7: return ks(r.choice(FULL)), False
    return ks(r.choice(SHORT)) + [r.choice(END)], True
def gen():
    text = ''.join(' '.join(r.choice(W) for _ in range(r.randint(0, 4))) + '\n' for _ in range(r.randint(1, 5)))
    k = []
    for _ in range(r.randint(0, 2)): k += ks(r.choice(AFTER[:4] + ['w', '$']))
    short = False
    for _ in range(r.randint(1, 3)):
        x = r.random()
        if x < .5: k += ks(r.choice(['', '', '2', '3', '9', '"a'])) + ['r', r.choice(['<C-v>', '<C-v>', '<C-q>'])]
        elif x < .85: k += [r.choice(['v', 'V', '<C-v>'])] + [r.choice('jlw$kh') for _ in range(r.randint(0, 3))] + ['r', '<C-v>']
        else:
            k += ['<C-v>'] + ['j'] * r.randint(0, 3) + ks(str(r.choice([3, 40, 255, 256, 257, 300, 700]))) + ['l', 'A'] + ks(r.choice(['x', 'é', '', '<Tab>'])) + ['<Esc>']
            for _ in range(r.randint(0, 2)): k += ks(r.choice(AFTER))
            continue
        c, short = code()
        k += c
        for _ in range(r.randint(2 if short else 0, 3)): k += ks(r.choice(AFTER))
    return {'text': text, 'keys': k + ['l', 'h']}
json.dump([gen() for _ in range(n)], open(sys.argv[3], 'w'), ensure_ascii=False)
