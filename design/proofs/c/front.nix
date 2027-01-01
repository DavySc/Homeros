# CompCert 3.17's C front end behind compcert4lean's bridge, for export.py: bin/bridge, and compcert.ini beside it.
let
  pkgs = import ../../../nixpkgs.nix;
  o = pkgs.ocaml-ng.ocamlPackages_4_14;
in pkgs.stdenv.mkDerivation {
  name = "compcert-front";
  src = pkgs.fetchurl {
    url = "https://github.com/AbsInt/CompCert/archive/refs/tags/v3.17.tar.gz";
    sha256 = "671425695c92d6c3a44d9f0833a803a9fa6b9199675a0b10dfdc131a0e2abffa";
  };
  bridge = ./.lake/packages/compcert4lean/bridge;   # the commit lake-manifest.json names
  nativeBuildInputs = [ pkgs.coq_8_20 o.ocaml o.menhir o.findlib ];
  buildInputs = [ o.menhirLib o.yojson o.zarith ];
  configurePhase = "patchShebangs . && ./configure x86_64-linux";
  buildPhase = ''
    make -j$NIX_BUILD_CORES depend && make -j$NIX_BUILD_CORES proof extraction ccomp
    cp $bridge/*.ml .
    dirs=$(for d in extraction lib common x86 backend cfrontend cparser driver export debug; do echo "-I $d"; done)
    ocamlfind ocamlopt -package yojson,zarith,menhirLib,str,unix -linkpkg $dirs \
      $(tools/modorder .depend.extr driver/CommonOptions.cmx driver/Frontend.cmx backend/PrintAsm.cmx x86/Asmexpand.cmx) \
      primitives.ml codecs.ml bridge.ml -o front
  '';
  installPhase = "install -D front $out/bin/bridge && cp -r compcert.ini runtime $out/";
}
