{
  description = "Homeros: build environment (make, then ./homeros FILE)";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs =
    { nixpkgs, ... }:
    let
      system = "x86_64-linux";
      pkgs = nixpkgs.legacyPackages.${system};

      # The code and src/image/build.mk target Debian's libstb-dev, whose
      # stb_image_resize.h is v1; nixpkgs' stb ships only stb_image_resize2.h
      # (a different API).  Same header, fetched from stb's deprecated/ directory.
      stb = pkgs.runCommand "stb-v1" { } ''
        mkdir $out
        cp ${pkgs.stb}/include/stb/stb_image.h $out/
        cp ${
          pkgs.fetchurl {
            url = "https://raw.githubusercontent.com/nothings/stb/21866938dc8288aec83f31bb02e655a0d3847cd7/deprecated/stb_image_resize.h";
            hash = "sha256-ag51rbq7SN+QMcLjnM2XQ3uyJv4x59SgHHv3ChjTLsY=";
          }
        } $out/stb_image_resize.h
      '';

      # The Makefile names /bin/bash and /usr/include/{stb,nanosvg}, which NixOS
      # lacks.  It also runs `nix build` itself (ghostty, zig, grammars), so the
      # editor cannot be a sandboxed derivation: build it in the checkout.
      homeros-make = pkgs.writeShellScriptBin "homeros-make" ''
        exec make SHELL=${pkgs.bash}/bin/bash STB=${stb} NSVG=${pkgs.nanosvg}/include/nanosvg "$@"
      '';
    in
    {
      # nix develop, then `homeros-make` and ./homeros FILE; mkShell brings gcc
      # and make.  The checks need more (make check's tools, CI's apt line).
      devShells.${system}.default = pkgs.mkShell {
        packages = with pkgs; [
          homeros-make
          pkg-config
          openssl
          freetype
          harfbuzz
          fontconfig
          wayland
          wayland-protocols
          wayland-scanner
          libxkbcommon
        ];
      };
    };
}
