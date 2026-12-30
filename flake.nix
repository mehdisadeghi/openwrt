{
  description = "Build environment for the OpenWrt sunxi / Radxa Cubie A5E tree";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";

  outputs = { self, nixpkgs }:
    let
      system = "x86_64-linux";
      pkgs = nixpkgs.legacyPackages.${system};

      # OpenWrt's build invokes host tools and generated scripts that assume a
      # conventional FHS layout (/bin/bash, /usr/bin, /lib, ...). nix does not
      # provide those, so run the build inside an FHS namespace (bubblewrap).
      # Use `nix run .# -- -c 'make ...'` to enter it.
      fhs = pkgs.buildFHSEnv {
        name = "openwrt-a5e";
        targetPkgs = pkgs: with pkgs; [
          bash coreutils findutils gnused gnugrep gnutar gzip bzip2 xz
          diffutils patch which gawk gettext
          gcc14 gnumake binutils
          ncurses ncurses.dev unzip file perl
          (python3.withPackages (ps: [ ps.setuptools ps.pyelftools ps.pyyaml ]))
          swig
          git curl wget
          qemu
          autoconf automake libtool bison flex m4
          zlib rsync ccache pkg-config openssl elfutils
          dtc quilt socat netcat-openbsd jq
        ];
        runScript = "bash";
        profile = ''
          # The FHS namespace has no systemd-resolved, so the inherited
          # 127.0.0.53 stub resolv.conf fails DNS. Use public resolvers.
          if ! grep -q '^nameserver' /etc/resolv.conf 2>/dev/null || grep -q '127.0.0.53' /etc/resolv.conf 2>/dev/null; then
            rm -f /etc/resolv.conf 2>/dev/null || true
            printf 'nameserver 1.1.1.1\nnameserver 8.8.8.8\n' > /etc/resolv.conf 2>/dev/null || true
          fi
          # CMake's find_path()/find_package(Iconv) searches FHS paths, not the
          # nix glibc sysroot the gcc wrapper injects via NIX_CFLAGS_COMPILE.
          export CMAKE_INCLUDE_PATH="${pkgs.glibc.dev}/include''${CMAKE_INCLUDE_PATH:+:$CMAKE_INCLUDE_PATH}"
          # Demote hardening / new-gcc warning-as-error flags for old host C code.
          export NIX_CFLAGS_COMPILE_BEFORE_x86_64_unknown_linux_gnu="\
        -Wno-error=format-security \
        -Wno-error=implicit-function-declaration \
        -Wno-error=implicit-int \
        -Wno-error=int-conversion \
        -Wno-error=incompatible-pointer-types \
        -Wno-error=return-mismatch \
        -Wno-error=designated-init \
        -Wno-error=multistatement-macros"
          # nix binutils' ar has no bfd-plugins symlink, so LTO static archives
          # (e.g. apk's libapk.a) get an empty symbol index and ld.bfd skips
          # their members. Use the gcc-ar/gcc-ranlib/gcc-nm wrappers, which live
          # in the real gcc package (gcc14.cc), not the gcc-wrapper. Symlink them
          # into a private bin dir on PATH (adding gcc14.cc to targetPkgs would
          # disturb the gcc sysroot / crti.o resolution).
          GCCAR_DIR="''${TMPDIR:-/tmp}/openwrt-a5e-gccar-bin.$$"
          mkdir -p "$GCCAR_DIR"
          for t in gcc-ar gcc-ranlib gcc-nm; do
            ln -sf "${pkgs.gcc14.cc}/bin/$t" "$GCCAR_DIR/$t"
          done
          export PATH="$GCCAR_DIR:$PATH"
          export AR=gcc-ar
          export RANLIB=gcc-ranlib
          export NM=gcc-nm
          # OpenWrt symlinks staging_dir/host/bin/python3 to a bare host python
          # without setuptools; u-boot's pylibfdt (and other host builds) import
          # it. Expose setuptools (pure-python) via PYTHONPATH so any python3
          # finds it.
          export PYTHONPATH="${pkgs.python3Packages.setuptools}/lib/python3.14/site-packages''${PYTHONPATH:+:$PYTHONPATH}"
          # nix stdenv exports host tool vars (AS=as, CC=gcc, ...) that leak into
          # OpenWrt cross-builds (TF-A feeds AS=as GCC-only flags). Cross-builds
          # select tools via CROSS_COMPILE, not these vars.
          unset AS CC CXX LD
        '';
      };
    in
    {
      packages.${system}.default = fhs;
      devShells.${system}.default = fhs.envOs or fhs;
    };
}