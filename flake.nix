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
      # (a different API).  Both headers from one stb commit, v1 from deprecated/.
      raw = f: hash: pkgs.fetchurl {
        url = "https://raw.githubusercontent.com/nothings/stb/21866938dc8288aec83f31bb02e655a0d3847cd7/${f}";
        inherit hash;
      };
      stb = pkgs.runCommand "stb-v1" { } ''
        mkdir $out
        cp ${raw "stb_image.h" "sha256-38Kq3aYpX2f2d1h3c/JeW/jIrUJ+0Nt8UYUlyR5y4CA="} $out/stb_image.h
        cp ${raw "deprecated/stb_image_resize.h" "sha256-ag51rbq7SN+QMcLjnM2XQ3uyJv4x59SgHHv3ChjTLsY="} $out/stb_image_resize.h
      '';

      # The Makefile names /bin/bash and /usr/include/{stb,nanosvg}, which NixOS
      # lacks.  It also runs `nix build` itself (ghostty, zig, grammars), so the
      # editor cannot be a sandboxed derivation: build it in the checkout.  Those
      # .nix files build from nixpkgs.nix's pinned revision, not this lock.
      dbgshim = import ./src/debug/dbgshim.nix pkgs;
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
          llvmPackages_23.clang-tools # clangd and clang-format, which C and C++ files start
          zig # whose release picks Zig's parser and zig fmt (F5.8)
          zls # Zig's language server, of the same release as zig
          odin # which SPC m m/r/t in a .odin file run (F5.10)
          ols # Odin's language server, and odinfmt
          # F5 in a C# file (F5.9): Microsoft's build of .NET (a source-built
          # runtime refuses a debugger) and the dbgshim homeros-clr loads
          dotnetCorePackages.sdk_10_0-bin
          dbgshim
          lua-language-server # which a .lua file starts (F5.11)
          stylua # which formats it on :w
          go # which SPC m in a .go file runs (F5.12)
          gopls # Go's language server
          gotools # goimports, which formats it on :w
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
        HOMEROS_DBGSHIM = "${dbgshim}/lib/libdbgshim.so";
      };
    };
}
