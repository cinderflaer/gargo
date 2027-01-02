{
  description = "GARGO (cleaned Gecko desktop browser engine) reproducible NixOS devShell";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  };

  outputs = { self, nixpkgs }:
    let
      # x86_64-linux only until octopus cabi_rt.ll is multi-arch.
      supportedSystems = [ "x86_64-linux" ];
      forAllSystems = nixpkgs.lib.genAttrs supportedSystems;
    in {
      devShells = forAllSystems (system:
        let
          pkgs = import nixpkgs { inherit system; };
          zlibNgCompat = pkgs.zlib-ng.override { withZlibCompat = true; };
        in {
          default = pkgs.mkShell {
            name = "gargo-dev";
            nativeBuildInputs = with pkgs; [
              clang
              lld
              llvm
              libclang
              rustc
              cargo
              rust-cbindgen
              nasm
              nodejs
              python3
              pkg-config
              gnumake
              m4
              perl
              unzip
              zip
              which
              diffutils
              findutils
              gnugrep
              gnused
              gawk
              bzip2
              xz
            ];
            buildInputs = with pkgs; [
              zlibNgCompat
              gtk3
              glib
              dbus
              dbus-glib
              pango
              cairo
              pixman
              fontconfig
              freetype
              harfbuzz
              atk
              gdk-pixbuf
              alsa-lib
              libpulseaudio
              pipewire
              libdrm
              mesa
              libGL
              wayland
              wayland-protocols
              libxkbcommon
              libx11
              libxext
              libxrender
              libxt
              libxcomposite
              libxdamage
              libxfixes
              libxrandr
              libxcursor
              libxi
              libxtst
              libxcb
              xorgproto
              libevent
              libffi
              pciutils
            ];

            shellHook = ''
              export CC=clang
              export CXX=clang++
              export AS=clang
              export LIBCLANG_PATH="${pkgs.libclang.lib}/lib"
              export LD_LIBRARY_PATH="${pkgs.lib.makeLibraryPath [
                pkgs.stdenv.cc.cc.lib
                zlibNgCompat
                pkgs.gtk3
                pkgs.glib
                pkgs.dbus.lib
                pkgs.dbus-glib
                pkgs.pango
                pkgs.cairo
                pkgs.pixman
                pkgs.fontconfig.lib
                pkgs.freetype
                pkgs.harfbuzz
                pkgs.atk
                pkgs.gdk-pixbuf
                pkgs.alsa-lib
                pkgs.libpulseaudio
                pkgs.pipewire
                pkgs.libdrm
                pkgs.mesa
                pkgs.libGL
                pkgs.wayland
                pkgs.libxkbcommon
                pkgs.libx11
                pkgs.libxext
                pkgs.libxrender
                pkgs.libxt
                pkgs.libxcomposite
                pkgs.libxdamage
                pkgs.libxfixes
                pkgs.libxrandr
                pkgs.libxcursor
                pkgs.libxi
                pkgs.libxtst
                pkgs.libxcb
                pkgs.libevent
                pkgs.libffi
              ]}:''${LD_LIBRARY_PATH:-}"
              export MOZCONFIG="$PWD/config/mozconfig.gargo"
              export PKG_CONFIG_PATH="${zlibNgCompat.dev}/lib/pkgconfig:''${PKG_CONFIG_PATH:-}"
              export ZLIB_CFLAGS="-I${zlibNgCompat.dev}/include"
              export ZLIB_LIBS="-L${zlibNgCompat}/lib -lz"
            '';
          };
        });
    };
}
