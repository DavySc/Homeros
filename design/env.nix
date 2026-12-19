let pkgs = import ../nixpkgs.nix;
  # Lean's release build (Davy, 2026-12-19: "Use lean 4.37 instead of 4.35
  # where possible"); the pinned nixpkgs has 4.35
  lean4 = pkgs.stdenv.mkDerivation {
    pname = "lean4"; version = "4.37.0";
    src = pkgs.fetchurl {
      url = "https://github.com/leanprover/lean4/releases/download/v4.37.0/lean-4.37.0-linux.tar.zst";
      sha256 = "0hssy9qyhk3lvd155cwzzj1kc12mdmx3wiqxrvrsg4c517v8v03v";
    };
    nativeBuildInputs = [ pkgs.zstd pkgs.autoPatchelfHook ];
    buildInputs = [ pkgs.stdenv.cc.cc.lib pkgs.zlib pkgs.ncurses pkgs.libxml2 ];
    autoPatchelfIgnoreMissingDeps = true;
    # only Lean's own commands on PATH: the release's clang and ld.lld
    # would shadow the system's (they still find their toolchain, by
    # /proc/self/exe)
    installPhase = "mkdir -p $out/bin $out/dist && cp -r . $out/dist/ && ln -s $out/dist/bin/lean $out/dist/bin/lake $out/bin/";
  };
in {
  tools = pkgs.buildEnv { name = "ned-tools"; paths = [ lean4 ] ++ (with pkgs; [ helix neovim emacs-nox tlaplus cbmc frama-c alloy6 hyperfine tmux zig tree-sitter python3Packages.pyte z3 cvc5 why3 valgrind ]); ignoreCollisions = true; };
}
