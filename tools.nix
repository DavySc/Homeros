# The check's tools: design/env.nix's, plus Wine and CBQN.  C libraries and
# fonts are not here: nix's libraries need a newer glibc than the system
# compiler links (packages 7 and 12, measured), so CI installs them, and the
# fonts the font tests pin, from apt.
let pkgs = import ./nixpkgs.nix;
in {
  tools = pkgs.buildEnv {
    name = "homeros-tools";
    paths = [ (import ./design/env.nix).tools
      pkgs.wineWow64Packages.stable   # package 9's tests; the minimal Wine has no X11 driver
      pkgs.cbqn                       # BQN's session (test_bqn, flow_bqn)
      pkgs.zls                        # Zig's language server (flow_zig), the release of env.nix's zig
      pkgs.rust-analyzer pkgs.cargo pkgs.rustc pkgs.clippy pkgs.rustfmt ];   # Rust (flow_rust, F5.5)
    ignoreCollisions = true;
  };
}
