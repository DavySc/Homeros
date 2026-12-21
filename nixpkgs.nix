# The one nixpkgs every .nix file here builds from, pinned so that a channel
# update cannot change Neovim, the grammars or the tools under recorded
# traces (nixpkgs-unstable of 2026-12-15 changed the Markdown highlights and
# turned test_core_markdown red without a commit of ours).  To move on: put a
# newer revision from https://releases.nixos.org/nixpkgs/ here with
# `nix-prefetch-url --unpack URL` as sha256 (both: a known hash returns the
# old tree whatever the URL), rm -rf build (the rules that run nix build do
# not depend on this file), then run make check and re-record what differs.
import (builtins.fetchTarball {
  url = "https://releases.nixos.org/nixpkgs/nixpkgs-27.05pre1140914.5845f98838c9/nixexprs.tar.xz";
  sha256 = "07iwj43zfzfi8zd88qsx9qx72wspb38vp49g7bkcf0qwdk6080f4";
}) {}
