#!/bin/sh
# Install a verified native Linux mcpp under a caller-owned directory.
set -eu
mkdir -p "$1"
cd "$1"
url=https://github.com/mcpp-community/mcpp/releases/latest/download
archive=mcpp-openkal-bundle.tar.gz
curl -fsSLO --retry 3 "$url/$archive"
curl -fsSLO --retry 3 "$url/$archive.sha256"
expected=$(awk '{print $1}' "$archive.sha256")
actual=$(sha256sum "$archive" | cut -d' ' -f1)
test "$expected" = "$actual" || {
    echo "mcpp bundle SHA-256 mismatch: expected $expected, got $actual" >&2
    exit 1
}
tar xzf "$archive" --strip-components=1
rm "$archive" "$archive.sha256"
bin/mcpp --version
bin/mcpp self config --mirror GLOBAL

# When pairing mcpp's managed LLVM/Clang toolchain with the distro glibc,
# expose only the kernel UAPI headers rather than the full distro libc ahead
# of the target sysroot. Callers building only OpenKal targets can set
# MCPP_SKIP_LINUX_UAPI=1 so host tools like openkal-tools:okld don't collide
# on duplicate kernel-abi providers.
arch=$(uname -m)
multiarch="${arch}-linux-gnu"
if [ "${MCPP_SKIP_LINUX_UAPI:-0}" != "1" ] && [ -d /usr/include/linux ] && [ -d "/usr/include/${multiarch}/asm" ]; then
    mkdir -p native/uapi
    ln -sfn /usr/include/linux /usr/include/asm-generic "/usr/include/${multiarch}/asm" native/uapi/
    cat >> config.toml <<CONFIG

[target.${arch}-linux-gnu]
sysroot = "glibc@system"
[target.${arch}-linux-gnu.layers]
kernel-abi = { path = "$PWD/native/uapi" }
CONFIG
fi
