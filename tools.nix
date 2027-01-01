# The check's tools: design/env.nix's, plus Wine, ZLS, Odin, ols, LuaLS,
# StyLua, Go's, clangd, .NET and dbgshim.
# C libraries and fonts are not here: nix's libraries need a newer glibc
# than the system compiler links (packages 7 and 12, measured), so CI
# installs them, and the fonts the font tests pin, from apt.
let pkgs = import ./nixpkgs.nix;
    dbgshim = import ./src/debug/dbgshim.nix pkgs;
in {
  tools = pkgs.buildEnv {
    name = "homeros-tools";
    paths = [ (import ./design/env.nix).tools
      pkgs.wineWow64Packages.stable   # package 9's tests; the minimal Wine has no X11 driver
      pkgs.zls                        # Zig's language server (flow_zig), the release of env.nix's zig
      # C# debugging (flow_cs_debug): Microsoft's build of .NET, since a
      # source-built runtime refuses a debugger (0x80131c3c, 3 of 3 runs;
      # the -bin build 5 of 5 passes, package 23, measured)
      pkgs.dotnetCorePackages.sdk_10_0-bin
      dbgshim
      pkgs.odin pkgs.ols              # Odin, its language server and odinfmt (flow_odin)
      pkgs.lua-language-server pkgs.stylua    # Lua's language server and formatter (flow_lua)
      pkgs.go pkgs.gopls pkgs.gotools     # Go, its language server and goimports (flow_go)
      pkgs.llvmPackages_23.clang-tools ]; # clangd (flow_cpp), the release flake.nix gives Davy
    ignoreCollisions = true;
  };
}
