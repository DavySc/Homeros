let pkgs = import ../nixpkgs.nix;
  # Lean's release build (Davy, 2026-12-19: "Use lean 4.37 instead of 4.35
  # where possible"); the pinned nixpkgs has 4.35
  lean4 = pkgs.stdenv.mkDerivation {
    pname = "lean4"; version = "4.37.0";
    src = pkgs.fetchurl {
      url = "https://github.com/leanprover/lean4/releases/download/v4.37.0/lean-4.37.0-linux.tar.zst";
      sha256 = "0hssy9qyhk3lvd155cwzzj1kc12mdmx3wiqxrvrsg4c517v8v03v";
    };
    nativeBuildInputs = [ pkgs.zstd ];
    # only the loader is set: the release finds its own libraries beside it
    # ($ORIGIN), and autoPatchelf's rewrite left its clang, ld.lld, leanc
    # and cadical (bv_decide) crashing at start (the review of PR 268)
    postFixup = "for f in $out/dist/bin/*; do patchelf --set-interpreter $(cat $NIX_CC/nix-support/dynamic-linker) $f || true; done";
    # only Lean's own commands on PATH: the release's clang and ld.lld
    # would shadow the system's
    installPhase = "mkdir -p $out/bin $out/dist && cp -r . $out/dist/ && ln -s $out/dist/bin/lean $out/dist/bin/lake $out/bin/";
  };
in {
  tools = pkgs.buildEnv { name = "ned-tools"; paths = [ lean4 ] ++ (with pkgs; [ helix neovim emacs-nox tlaplus cbmc frama-c alloy6 hyperfine tmux zig tree-sitter python3Packages.pyte z3 cvc5 why3 valgrind ]); ignoreCollisions = true; };
}
