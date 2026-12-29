#!/bin/bash
# Build the TB371FC kernel v10 Image. Compile only: no packaging, no device access.
# Usage: CLANG=<clang dir> GCC64=<gcc dir> GCC32=<gcc dir> ./build.sh nonroot|ksunext [output dir]
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
case "${1:-}" in nonroot) n=109;; ksunext) n=110;; *) echo "usage: $0 nonroot|ksunext [output dir]" >&2; exit 2;; esac
out=$(realpath -m "${2:-$here/out-$1}")
export PATH="${CLANG:?}/bin:${GCC64:?}/bin:${GCC32:?}/bin:$PATH"
export KBUILD_BUILD_VERSION=$n KBUILD_BUILD_USER="${KBUILD_BUILD_USER:-tb371fc}" KBUILD_BUILD_HOST="${KBUILD_BUILD_HOST:-local}"
export KBUILD_BUILD_TIMESTAMP="${KBUILD_BUILD_TIMESTAMP:-$(LC_ALL=C date '+%a %b %e %T %z %Y')}"
mkdir -p "$out/certs"
cp "$here/config-$n-$1" "$out/.config"
# The genkey file must be older than the certificate, or kbuild generates a new key.
cp "$here/certs/x509.genkey" "$out/certs/x509.genkey"; touch -d '1 minute ago' "$out/certs/x509.genkey"
cp "$here/certs/module-signing-cert.pem" "$out/certs/signing_key.pem"
# LOCALVERSION=+ keeps the released name (4.19.325-perf+), which existing modules require.
args=(-C "$here/kernel" -j"${JOBS:-$(nproc)}" O="$out" ARCH=arm64 CC=clang CLANG_TRIPLE=aarch64-linux-gnu-
  CROSS_COMPILE=aarch64-linux-android- CROSS_COMPILE_ARM32=arm-linux-androideabi- KCFLAGS=-Wno-error
  LOCALVERSION=+ KSU_VERSION_OVERRIDE=33327 KSU_VERSION_TAG_OVERRIDE=v3.4.0-legacy)
make "${args[@]}" olddefconfig
make "${args[@]}" Image Image.gz
sha256sum "$out/arch/arm64/boot/Image"
