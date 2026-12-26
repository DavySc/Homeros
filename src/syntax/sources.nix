# The C sources package 12 builds (build.mk): tree-sitter's runtime and the
# grammars and queries Neovim bundles, all from the nixpkgs that gives the
# check its Neovim, so tests/test_syntax.c compares like with like.  Only
# sources come from nix: its libraries need a newer glibc than our compiler.
let
  pkgs = import ../../nixpkgs.nix;
  nv = pkgs.neovim-unwrapped;
  p = nv.treesitter-parsers;
  ts = pkgs.vimPlugins.nvim-treesitter;
  # nvim-treesitter's built grammars, with their sources kept
  keep = g: g.overrideAttrs (o: {
    postInstall = (o.postInstall or "") + "cp -r src $out/src\n";
  });
  rust = keep ts.builtGrammars.rust;
  glsl = keep ts.builtGrammars.glsl;
  nix = keep ts.builtGrammars.nix;
  cmake = keep ts.builtGrammars.cmake;
  systemverilog = keep ts.builtGrammars.systemverilog;
  cpp = keep ts.builtGrammars.cpp;
  c_sharp = keep ts.builtGrammars.c_sharp;
  racket = keep ts.builtGrammars.racket;
  odin = keep ts.builtGrammars.odin;
  go = keep ts.builtGrammars.go;
in
pkgs.runCommandLocal "homeros-syntax-src" { } ''
  mkdir -p $out/c $out/lua $out/markdown
  ln -s ${pkgs.tree-sitter.src} $out/tree-sitter
  tar xzf ${p.c.src} -C $out/c --strip-components=1
  tar xzf ${p.lua.src} -C $out/lua --strip-components=1
  tar xzf ${p.markdown.src} -C $out/markdown --strip-components=1
  mkdir -p $out/queries
  for l in c lua markdown markdown_inline; do ln -s ${nv}/share/nvim/runtime/queries/$l $out/queries/$l; done
  for l in rust glsl nix cmake systemverilog cpp c_sharp racket odin go; do ln -s ${ts}/runtime/queries/$l $out/queries/$l; done
  # Neovim bundles no JSON grammar: tests/test_json.c checks JSON's colours
  # against tree-sitter-json and nvim-treesitter's colours for it
  ln -s ${pkgs.tree-sitter-grammars.tree-sitter-json}/parser $out/json.so
  ln -s ${pkgs.vimPlugins.nvim-treesitter.src}/runtime/queries/json/highlights.scm $out/json.scm
  ln -s ${rust}/src $out/rust
  ln -s ${glsl}/src $out/glsl
  ln -s ${nix}/src $out/nix
  ln -s ${cmake}/src $out/cmake
  ln -s ${systemverilog}/src $out/systemverilog
  ln -s ${cpp}/src $out/cpp
  ln -s ${c_sharp}/src $out/c_sharp
  ln -s ${racket}/src $out/racket
  ln -s ${odin}/src $out/odin
  ln -s ${go}/src $out/go
  mkdir -p $out/nvim/parser $out/nvim/queries $out/corpus
  ln -s ${rust}/parser $out/nvim/parser/rust.so
  ln -s ${glsl}/parser $out/nvim/parser/glsl.so
  ln -s ${nix}/parser $out/nvim/parser/nix.so
  ln -s ${cmake}/parser $out/nvim/parser/cmake.so
  ln -s ${systemverilog}/parser $out/nvim/parser/systemverilog.so
  ln -s ${cpp}/parser $out/nvim/parser/cpp.so
  ln -s ${c_sharp}/parser $out/nvim/parser/c_sharp.so
  ln -s ${racket}/parser $out/nvim/parser/racket.so
  ln -s ${odin}/parser $out/nvim/parser/odin.so
  ln -s ${go}/parser $out/nvim/parser/go.so
  for l in rust glsl nix cmake systemverilog cpp c_sharp racket odin go; do ln -s ${ts}/runtime/queries/$l $out/nvim/queries/$l; done
  # Zig is coloured by Zig's own parser (zig.zig); Neovim's side of
  # tests/test_syntax_zig.c is nvim-treesitter's Zig grammar and queries,
  # and the corpus the std of the Zig release nixpkgs builds
  ln -s ${ts.builtGrammars.zig}/parser $out/nvim/parser/zig.so
  ln -s ${ts}/runtime/queries/zig $out/nvim/queries/zig
  ln -s ${pkgs.zig.src}/lib/std $out/corpus/zig
  ln -s ${pkgs.ripgrep.src}/crates/printer/src $out/corpus/rust
  # glslang's test shaders (some are meant to fail to compile)
  ln -s ${pkgs.glslang.src}/Test $out/corpus/glsl
  # nixpkgs' writers: shell, Python, Rust and Lua in Nix strings
  ln -s ${pkgs.path}/pkgs/build-support/writers $out/corpus/nix
  # CMake's own modules, and Verilator's SystemVerilog tests
  mkdir $out/corpus/cmake
  tar xzf ${pkgs.cmake.src} -C $out/corpus/cmake --strip-components=2 --wildcards '*/Modules/*.cmake'
  ln -s ${pkgs.verilator.src}/test_regress/t $out/corpus/systemverilog
  # fmt's tests: C++ of today's kinds (templates, lambdas, constexpr)
  ln -s ${pkgs.fmt.src}/test $out/corpus/cpp
  # Pinta's effects: C# of today's kinds (file-scoped namespaces, records,
  # switch expressions, pattern matching)
  ln -s ${pkgs.pinta.src}/Pinta.Effects/Effects $out/corpus/c_sharp
  # Racket's own library: the racket collection as Racket 9.3 installs it
  ln -s ${pkgs.racket-minimal}/share/racket/collects/racket $out/corpus/racket
  # Odin's own core library, as the Odin release nixpkgs builds ships it
  ln -s ${pkgs.odin}/share/core $out/corpus/odin
  # Go's own net/http, as the Go release nixpkgs builds ships it
  ln -s ${pkgs.go}/share/go/src/net/http $out/corpus/go
''
