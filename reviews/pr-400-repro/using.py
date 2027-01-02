import sys
sys.path.insert(0, '.'); from clr import Clr
c = Clr(sys.argv[1], __import__('os').path.abspath('using/bin/Debug/net8.0/Uu.dll'), ''); c.stop(30); at = c.places('Program.cs:5'); c.run(at=at); e = c.stop(20)
print(e['kind'], c.stack(e['thread'])); c.end()
