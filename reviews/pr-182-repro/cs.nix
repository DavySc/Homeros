let pkgs = import (builtins.fetchTarball "https://channels.nixos.org/nixpkgs-unstable/nixexprs.tar.xz") {};
in pkgs.buildEnv { name = "cs"; paths = [ pkgs.csharp-ls pkgs.dotnet-sdk_10 ]; ignoreCollisions = true; }
