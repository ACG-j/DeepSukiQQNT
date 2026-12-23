# Run from the repository root with the same CLANG64 toolchain as mcpp.
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$prefix = $env:CLANG64_PREFIX
foreach ($name in 'libssl.a', 'libcrypto.a', 'libcares.a', 'libz.a') {
  if (-not (Test-Path -LiteralPath "$prefix/lib/$name" -PathType Leaf)) {
    throw "Missing CLANG64 static archive: $name"
  }
}
$trantor = python -c 'from scripts.build_release import fetch_trantor; print(fetch_trantor().as_posix())' |
  Select-Object -Last 1
$install = $env:TRANTOR_PREFIX
cmake -S $trantor -B build/trantor-mcpp-windows -G Ninja `
  "-DCMAKE_C_COMPILER=$prefix/bin/clang.exe" "-DCMAKE_CXX_COMPILER=$prefix/bin/clang++.exe" `
  "-DCMAKE_CXX_FLAGS=-stdlib=libc++ -Wno-error=deprecated-declarations -Wno-error=unused-result -Wno-unused-command-line-argument" `
  "-DCMAKE_PREFIX_PATH=$prefix" "-DCMAKE_INSTALL_PREFIX=$install" -DCMAKE_INSTALL_LIBDIR=lib `
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DBUILD_SHARED_LIBS=OFF `
  -DTRANTOR_USE_TLS=openssl -DOPENSSL_USE_STATIC_LIBS=ON `
  "-DOPENSSL_INCLUDE_DIR=$prefix/include" "-DOPENSSL_SSL_LIBRARY=$prefix/lib/libssl.a" `
  "-DOPENSSL_CRYPTO_LIBRARY=$prefix/lib/libcrypto.a" `
  "-DC-ARES_INCLUDE_DIRS=$prefix/include" "-DC-ARES_LIBRARIES=$prefix/lib/libcares.a"
cmake --build build/trantor-mcpp-windows -j3
cmake --install build/trantor-mcpp-windows
