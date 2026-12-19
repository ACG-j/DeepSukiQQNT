#!/bin/sh
# Install a verified native Linux mcpp under a caller-owned directory.
set -eu
mkdir -p "$1"
cd "$1"
url=https://github.com/mcpp-community/mcpp/releases/latest/download
archive="mcpp-linux-$(uname -m).tar.gz"
curl -fsSLO --retry 3 "$url/$archive"
curl -fsSLO --retry 3 "$url/$archive.sha256"
sha256sum -c "$archive.sha256"
tar xzf "$archive" --strip-components=1
rm "$archive" "$archive.sha256"
bin/mcpp --version
bin/mcpp self config --mirror GLOBAL
