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
      packageInputs = pkgs: {
        inherit shortRev;
        inherit (pkgs.linuxPackages) kernel;
      };
      eachSystem = lib.genAttrs [
        "aarch64-linux"
        "x86_64-linux"
      ];
      overlay = final: prev: {
        yeetmouse = final.callPackage ./package.nix (packageInputs final);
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
          yeetmouse = pkgs.callPackage ./package.nix (packageInputs pkgs);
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
              libevdev
              libGL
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
