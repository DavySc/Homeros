# Writes help.h, the glyphs, name and K's text of each page, from BQN's own REPL
# help (mlochbaum/BQN help/, ISC licence):
#   python3 src/bqn/help.py BQN-CHECKOUT COMMIT > src/bqn/help.h
# Each page as it is, without its first line (a link to the web page) and
# its links to the full documentation; its other links, relative to the
# repository and to other help pages, go to the web pages (gx opens them).
# The licence's notice heads help.h, as ISC asks.
import re, sys
d = sys.argv[1] + '/help/'
rows = re.findall(r'^\| (.+?) \| \[([^]]*)\]\(([^)]+)\) \|$', open(d + 'README.md', encoding='utf-8').read(), re.M)
# the arguments' and operands' other spellings share their page
also = {'𝕨': '𝕎', '𝕩': '𝕏', '𝔽': '𝕗', '𝔾': '𝕘', '𝕊': '𝕤', '𝕣': ''}
def c(s): return '"' + s.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n"\n\t"') + '"'
# ISC asks that its notice travel with every copy
lic = open(sys.argv[1] + '/LICENSE', encoding='utf-8').read().strip('\n').replace('*/', '* /')
print('/* K\'s help: mlochbaum/BQN %s, help/, by src/bqn/help.py.  Its licence:\n\n%s */' % (sys.argv[2], lic))
for sym, name, page in rows:
    t = open(d + page, encoding='utf-8').read().split('\n', 1)[1]
    t = re.sub(r'^\[→full documentation\]\([^)]*\)\n', '', t, flags=re.M)
    t = re.sub(r'\]\(\.\./(\w+/[\w-]+)\.md', r'](https://mlochbaum.github.io/BQN/\1.html', t)
    t = re.sub(r'\]\(([\w-]+)\.md', r'](https://mlochbaum.github.io/BQN/help/\1.html', t)
    t = re.sub(r'\n{3,}', '\n\n', t).strip('\n')
    gs = ''.join(a or b for a, b in re.findall(r'`` (.) ``|`\\?(.)`', sym))
    print('{ %s, %s, %s },' % (c(gs + ''.join(also.get(g, '') for g in gs)), c(name), c(t)))
