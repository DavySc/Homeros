# Microsoft's dbgshim, which homeros-clr debugs .NET through: only in NuGet,
# so its package, pinned; at lib/libdbgshim.so (HOMEROS_DBGSHIM).  Taken by
# tools.nix (the check) and flake.nix (Davy's NixOS shell).
pkgs: pkgs.runCommand "dbgshim-10.0.750501" {
  src = pkgs.fetchzip {
    url = "https://api.nuget.org/v3-flatcontainer/microsoft.diagnostics.dbgshim.linux-x64/10.0.750501/microsoft.diagnostics.dbgshim.linux-x64.10.0.750501.nupkg";
    extension = "zip"; stripRoot = false;
    sha256 = "0gn6646p2rlca0izhp0mk9b0ivbrazs8yiylbcsrxcvdi1y5vl4v";
  };
} "install -D $src/runtimes/linux-x64/native/libdbgshim.so $out/lib/libdbgshim.so"
