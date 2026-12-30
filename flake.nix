{
  description = "The dev flake for pepper, an HTTP client library utilizing libcurl";

  inputs = {
    nixpkgs.url = "github:nixos/nixpkgs?ref=nixos-unstable";
    htils.url = "github:h4rldev/htils";
    conjure.url = "git+https://codeberg.org/h4rl/conjure";
  };

  outputs = {
    self, nixpkgs, htils, conjure
  }: let
    systems = ["x86_64-linux" "aarch64-linux" "aarch64-darwin"];
    forAllSystems = f: nixpkgs.lib.genAttrs systems (system: f (import nixpkgs {inherit system;}));
  in {
    packages = forAllSystems (pkgs: let
      system = pkgs.stdenv.hostPlatform.system;
      libExt =
        if pkgs.stdenv.hostPlatform.isDarwin
        then "dylib"
        else "so";

      mkPepper = {
        name,
        profile,
      }: let
        artifact = "lib/${profile}/libpepper.${libExt}";
      in
        pkgs.stdenv.mkDerivation {
          pname = name;
          version = "0.1.0";

          src = ./.;

          nativeBuildInputs = [
            conjure.packages.${system}.default
            pkgs.gcc
            pkgs.mold
            pkgs.pkg-config
          ];

          buildInputs = [
            htils.packages.${system}.htils-threadsafe
            pkgs.curl
          ];

          buildPhase = ''
            runHook preBuild
            conjure as ${profile} build --no-progress
            runHook postBuild
          '';

          doCheck = true;
          checkPhase = ''
            runHook preCheck
            conjure as debug test --no-progress
            runHook postCheck
          '';

          installPhase = ''
            runHook preInstall
            mkdir -p $out/lib/pkgconfig
            mkdir -p $out/include/pepper

            cp ${artifact} $out/lib
            sed -e "s|^prefix=.*|prefix=$out|" \
              -e "s|^libdir=.*|libdir=$out/lib|" \
              lib/${profile}/pkgconfig/pepper.pc \
              > $out/lib/pkgconfig/pepper.pc

            cp include/pepper.h $out/include
            cp include/pepper/*.h $out/include/pepper

            runHook postInstall
          '';
        };
    in {
      pepper = mkPepper {
        name = "pepper";
        profile = "release";
      };

      pepper-debug = mkPepper {
        name = "pepper-debug";
        profile = "debug";
      };
    });

    devShells = forAllSystems (pkgs: {
      default = pkgs.mkShell {
        name = "pepper-dev";

        buildInputs = with pkgs; [
          gcc
          mold
          pkg-config

          curl
          htils.packages.${pkgs.stdenv.hostPlatform.system}.htils-threadsafe
          htils.packages.${pkgs.stdenv.hostPlatform.system}.htils-debug-threadsafe
        ];

        packages = with pkgs; [
          clang-tools
          pandoc
          doxygen
          conjure.packages.${pkgs.stdenv.hostPlatform.system}.default
          rom
        ];
      };
    });
  };
}
