{
  description = "Gargoyle (cleaned Gecko desktop browser) reproducible NixOS devShell";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  };

  outputs = { self, nixpkgs }:
    let
      supportedSystems = [ "x86_64-linux" "aarch64-linux" ];
      forAllSystems = nixpkgs.lib.genAttrs supportedSystems;
    in {
      devShells = forAllSystems (system:
        let
          pkgs = import nixpkgs { inherit system; };
          zlibNgCompat = pkgs.zlib-ng.override { withZlibCompat = true; };
        in {
          default = pkgs.mkShell {
            name = "gargoyle-dev";
            packages = with pkgs; [
              clang
              lld
              llvm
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
              zlibNgCompat
            ];

            shellHook = ''
              export CC=clang
              export CXX=clang++
              export MOZCONFIG="$PWD/mozconfig.gargoyle"
              export PKG_CONFIG_PATH="${zlibNgCompat}/lib/pkgconfig:''${PKG_CONFIG_PATH:-}"
              export ZLIB_CFLAGS="-I${zlibNgCompat}/include"
              export ZLIB_LIBS="-L${zlibNgCompat}/lib -lz"
            '';
          };
        });
    };
}
