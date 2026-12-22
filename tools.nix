# The check's tools: design/env.nix's, plus Wine, ZLS, Odin and ols, .NET
# and dbgshim.  C libraries and fonts are not here: nix's libraries need a
# newer glibc than the system compiler links (packages 7 and 12, measured),
# so CI installs them, and the fonts the font tests pin, from apt.
let pkgs = import ./nixpkgs.nix;
    # Microsoft's dbgshim, which homeros-clr debugs .NET through: only in
    # NuGet, so its package, pinned; at lib/libdbgshim.so (HOMEROS_DBGSHIM)
    dbgshim = pkgs.runCommand "dbgshim-10.0.750501" {
      src = pkgs.fetchzip {
        url = "https://api.nuget.org/v3-flatcontainer/microsoft.diagnostics.dbgshim.linux-x64/10.0.750501/microsoft.diagnostics.dbgshim.linux-x64.10.0.750501.nupkg";
        extension = "zip"; stripRoot = false;
        sha256 = "0gn6646p2rlca0izhp0mk9b0ivbrazs8yiylbcsrxcvdi1y5vl4v";
      };
    } "install -D $src/runtimes/linux-x64/native/libdbgshim.so $out/lib/libdbgshim.so";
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
      pkgs.odin pkgs.ols ];           # Odin, its language server and odinfmt (flow_odin)
    ignoreCollisions = true;
  };
}
