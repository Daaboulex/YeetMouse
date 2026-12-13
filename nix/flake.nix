{
  description = "A fork of a fork of the Linux mouse driver with acceleration. Now with GUI and some other improvements!";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";
  };

  outputs =
    inputs@{ self, nixpkgs }:
    let
      inherit (inputs.nixpkgs) lib;
      shortRev = if (self ? shortRev) then self.shortRev else self.dirtyRev;
      # The userspace package needs no kernel; only the optional module does.
      packageInputs = pkgs: {
        inherit shortRev;
      };
      driverInputs = pkgs: {
        inherit shortRev;
        inherit (pkgs.linuxPackages) kernel;
      };
      eachSystem = lib.genAttrs [
        "aarch64-linux"
        "x86_64-linux"
      ];
      overlay = final: prev: {
        yeetmouse = final.callPackage ./package.nix (packageInputs final);
        yeetmouse-driver = final.callPackage ./driver.nix (driverInputs final);
      };
    in
    {
      inherit inputs;
      nixosModules.default = import ./module.nix shortRev;
      overlays.default = overlay;
      packages = eachSystem (
        system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
        in
        {
          default = pkgs.callPackage ./package.nix (packageInputs pkgs);
          yeetmouse = pkgs.callPackage ./package.nix (packageInputs pkgs);
          yeetmouse-driver = pkgs.callPackage ./driver.nix (driverInputs pkgs);
        }
      );
      devShells = eachSystem (
        system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
        in
        {
          default = pkgs.mkShell {
            packages = with pkgs; [
              cmake
              pkg-config
              gcc
              clang
              lld
              glfw
              libGL
              libevdev
              systemdLibs
              libxkbcommon
              wayland
              zenity
              python3
              udev
            ];
            shellHook = ''
              export DEVSHELL_STATE="$PWD/.devshell"
              mkdir -p "$DEVSHELL_STATE/tmp" "$DEVSHELL_STATE/cache"
              export TMPDIR="$DEVSHELL_STATE/tmp"
              export XDG_CACHE_HOME="$DEVSHELL_STATE/cache"
            '';
          };
        }
      );
    };
}