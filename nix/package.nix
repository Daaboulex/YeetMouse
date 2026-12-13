{
  lib,
  makeDesktopItem,
  pkgs,
  stdenv,
  shortRev ? "dev",
}:

# The userspace package: yeetmoused (the daemon that grabs the mice and
# accelerates their packets), yeetmousectl and the GUI. It needs no kernel
# and compiles no out-of-tree module; the kernel module lives in driver.nix.
stdenv.mkDerivation rec {
  pname = "yeetmouse";
  version = shortRev;
  src = lib.fileset.toSource {
    root = ./..;
    fileset = ./..;
  };

  setSourceRoot = "export sourceRoot=$(pwd)/source";
  nativeBuildInputs =
    with pkgs;
    [
      pkg-config
      makeWrapper
      autoPatchelfHook
      copyDesktopItems
    ];
  buildInputs =
    with pkgs;
    [
      stdenv.cc.cc.lib
      glfw3
      libGL
      libevdev
      systemdLibs
    ];

  buildPhase = ''
    runHook preBuild
    make -j$NIX_BUILD_CORES -C $sourceRoot/daemon CC=$CC
    make -j$NIX_BUILD_CORES -C $sourceRoot/tools/yeetmousectl CC=$CC CXX=$CXX
    make -j$NIX_BUILD_CORES -C $sourceRoot/tray CC=$CC CXX=$CXX
    make -j$NIX_BUILD_CORES -C $sourceRoot/gui CC=$CC CXX=$CXX
    runHook postBuild
  '';

  installPhase =
    let
      PATH = [ pkgs.zenity ];
    in
    /* sh */ ''
      runHook preInstall
      install -Dm755 $sourceRoot/daemon/yeetmoused $out/bin/yeetmoused
      install -Dm755 $sourceRoot/tools/yeetmousectl/yeetmousectl $out/bin/yeetmousectl
      install -Dm755 $sourceRoot/tray/yeetmouse-tray $out/bin/yeetmouse-tray
      install -Dm755 $sourceRoot/gui/YeetMouseGui $out/bin/yeetmouse
      wrapProgram $out/bin/yeetmouse \
        --prefix PATH : ${lib.makeBinPath PATH}
      wrapProgram $out/bin/yeetmouse-tray \
        --prefix PATH : ${lib.makeBinPath PATH}
      install -Dm644 $sourceRoot/media/yeetmouse.png \
        $out/share/icons/hicolor/256x256/apps/yeetmouse.png
      install -Dm644 $sourceRoot/media/yeetmouse.svg \
        $out/share/icons/hicolor/scalable/apps/yeetmouse.svg
      for icon in active claimed paused offline; do
        install -Dm644 "$sourceRoot/media/yeetmouse-tray-$icon.svg" \
          "$out/share/icons/hicolor/scalable/status/yeetmouse-tray-$icon.svg"
        install -Dm644 "$sourceRoot/media/yeetmouse-tray-$icon.svg" \
          "$out/share/yeetmouse/icons/yeetmouse-tray-$icon.svg"
      done
      runHook postInstall
    '';

  LD_LIBRARY_PATH = "/run/opengl-driver/lib:${lib.makeLibraryPath buildInputs}";

  desktopItems = [
    (makeDesktopItem {
      name = pname;
      exec = pname;
      icon = pname;
      type = "Application";
      desktopName = "YeetMouse";
      startupWMClass = "yeetmouse";
      comment = "Configure mouse acceleration curves and per-device profiles";
      categories = [
        "Settings"
        "HardwareSettings"
      ];
    })
  ];

  meta.mainProgram = "yeetmouse";
}