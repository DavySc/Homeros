let pkgs = import ../../nixpkgs.nix; in pkgs.stdenv.mkDerivation {
  pname = "lean4"; version = "4.37.0";
  src = pkgs.fetchurl { url = "https://github.com/leanprover/lean4/releases/download/v4.37.0/lean-4.37.0-linux.tar.zst"; sha256 = "0hssy9qyhk3lvd155cwzzj1kc12mdmx3wiqxrvrsg4c517v8v03v"; };
  nativeBuildInputs = [ pkgs.zstd pkgs.patchelf ];
  postFixup = "for f in $out/dist/bin/*; do patchelf --set-interpreter $(cat $NIX_CC/nix-support/dynamic-linker) $f || true; done";
  installPhase = "mkdir -p $out/bin $out/dist && cp -r . $out/dist/ && ln -s $out/dist/bin/lean $out/dist/bin/lake $out/bin/";
}