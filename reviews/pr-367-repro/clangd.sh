#!/bin/bash
# which compile_commands.json the real clangd loads for each spelling of the value (run in an empty directory)
mkdir -p p/out/dbg p/build && cd p && printf 'int main(){return 0;}\n' > m.cpp
for d in out/dbg build; do printf '[{"directory":"%s","command":"clang++ -c m.cpp","file":"m.cpp"}]' "$PWD" > $d/compile_commands.json; done
for v in 'out/dbg' 'out/dbg ' 'out/dbg # c' '"out/dbg"' "'out/dbg'"; do
  printf 'CompileFlags:\n  CompilationDatabase: %s\n' "$v" > .clangd
  echo "[$v]: $(clangd --check=m.cpp 2>&1 | grep -a -o 'Loaded compilation database from [^ ]*' | sort -u)"
done
