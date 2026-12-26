# The check's tools: design/env.nix's, plus Wine, ZLS, Odin, ols, LuaLS,
# StyLua and Go's.
# C libraries and fonts are not here: nix's libraries need a newer glibc
# than the system compiler links (packages 7 and 12, measured), so CI
# installs them, and the fonts the font tests pin, from apt.
let pkgs = import ./nixpkgs.nix;
in {
  tools = pkgs.buildEnv {
    name = "homeros-tools";
    paths = [ (import ./design/env.nix).tools
      pkgs.wineWow64Packages.stable   # package 9's tests; the minimal Wine has no X11 driver
      pkgs.zls                        # Zig's language server (flow_zig), the release of env.nix's zig
      pkgs.odin pkgs.ols              # Odin, its language server and odinfmt (flow_odin)
      pkgs.lua-language-server pkgs.stylua    # Lua's language server and formatter (flow_lua)
      pkgs.go pkgs.gopls pkgs.gotools ];   # Go, its language server and goimports (flow_go)
    ignoreCollisions = true;
  };
}
