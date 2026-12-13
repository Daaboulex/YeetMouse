{
  lib,
  pkgs,
  stdenv,
  kernel,
  shortRev ? "dev",
}:

# The optional out-of-tree kernel module, for kernels that take it. The
# userspace package (package.nix) is the default backend and never builds
# this; hardware.yeetmouse.backend = "kernel" in module.nix pulls it in.
stdenv.mkDerivation rec {
  pname = "yeetmouse-driver";
  version = shortRev;
  src = lib.fileset.toSource {
    root = ./..;
    fileset = ./..;
  };

  setSourceRoot = "export sourceRoot=$(pwd)/source";
  nativeBuildInputs = with pkgs; kernel.moduleBuildDependencies;

  makeFlags =
    let
      kernelBuild = "${kernel.dev}/lib/modules/${kernel.modDirVersion}/build";
    in
    kernel.commonMakeFlags
    ++ [
      "KBUILD_OUTPUT=${kernelBuild}"
      "-C"
      kernelBuild
      "M=$(sourceRoot)/driver"
    ];

  buildFlags = [ "modules" ];
  installFlags = [ "INSTALL_MOD_PATH=${placeholder "out"}" ];
  installTargets = [ "modules_install" ];

  meta.description = "YeetMouse kernel module: USB HID input handler applying mouse acceleration";
}