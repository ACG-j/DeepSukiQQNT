# 使用 mcpp 开发 DeepSukiQQNT

命名模块开发优先使用 mcpp 和 mcppls。`mcpp` 直接编译 `qqnt/src`、`qqnt_onebot` 和 `qqnt_probe`，不调用 CMake 构建主程序。两套构建共用源码，分别写入 `target/` 和 `build/`；Linux 双架构及 Windows x64/ARM64 的 CI、候选包和标签发布使用 mcpp 编译 QQNT，CMake 只保留给第三方库和本地兼容入口。

## 构建、运行与测试

安装 [mcpp](https://github.com/mcpp-community/mcpp/releases)，用 `mcpp --version` 确认不是同名 C 预处理器。项目不锁定 mcpp、mcppls 或编译器版本，以 LLVM/Clang + `libc++` 为主，先用 `mcpp why toolchain` 核对实际选择，也可用 `--toolchain`（例如 `llvm@latest`）或 `--target` 显式选择。工具链需要支持 C++26 模式、`import std;` 和 `build.mcpp` 的模块接口；首次构建和首次测试分别需要获取普通依赖和开发依赖。工具链、索引和包缓存就绪后可加 `--offline`。

原生 Linux 开发首次准备（需系统 OpenSSL、zlib、c-ares 开发包、CMake、Ninja、Python 3）：

```sh
python3 scripts/prepare_mcpp.py --trantor  # 校验源包，安装到 build/mcpp-deps，生成完整编辑器数据库
mcpp build --release --strict -j auto
```

已有 Trantor 和 SKP_Silk_SDK 时去掉 `--trantor`。显式前缀优先；项目内默认前缀只供原生 Linux GNU 使用。新增文件、更新依赖或切换分支后，运行 `python3 scripts/prepare_mcpp.py` 即可重新扫描，不编译业务代码，也不运行测试。该脚本不会修改用户级编辑器配置。

`mcpp.toml` 管理 `nlohmann.json` 和仅供测试的 `compat.catch2`。另行准备 OpenSSL、zlib、c-ares、Trantor 和 SKP_Silk_SDK，使用同一套目标 ABI。不要在 mcpp 前缀中混入其他版本的 Catch2 或 JSON 头，避免遮蔽包内头。CMake 仍用自己的 `find_package`。

`DEEPSUKI_MCPP_PREFIX` 接受一个或多个以分号分隔的安装前缀（每个前缀下使用 `include/`、`lib/` 或 `lib64/`），可复用已安装的开发库：

| 目标 | 依赖准备 |
| --- | --- |
| Linux | 本机 glibc 构建会检查系统开发库目录，也可显式设置前缀。其他 ABI 或交叉目标使用目标自己的依赖前缀。 |
| macOS | 指向各依赖的安装前缀，例如 Homebrew 的 `brew --prefix <包名>`，或统一的安装前缀。依赖应面向相同架构和 C++ ABI。 |
| Windows | 指向为目标准备的**静态**开发库。使用对应架构的 MinGW-w64 GNU 依赖，不混用 MSVC 库。PowerShell 中用 `$env:DEEPSUKI_MCPP_PREFIX = 'C:/path/to/deps'` 设置。 |

交叉编译时不要给目标传入宿主机的 C/C++ 库。例如可为 `x86_64-windows-gnu` 准备 MinGW 前缀，再运行 `mcpp build --target x86_64-windows-gnu`。

```sh
export DEEPSUKI_MCPP_PREFIX="$HOME/.local/deepsuki-deps"  # 仅在依赖装在这里时设置
mcpp build --strict                                  # 默认 dev，带调试信息、增量构建
mcpp build --release --strict                        # 优化构建
mcpp run --release qqnt_onebot -- --help              # 不连接 QQ，不写配置
mcpp run --release qqnt_probe -- --help
mcpp test --profile release --timeout 90              # 运行原有 Catch2 套件
```

`mcpp test` 从开发依赖构建 Catch2（含 `main`），并把现有 C++ 测试链接为一个 Catch2 程序。它不会运行 CTest 的 Python 集成测试。真实签名服务测试默认跳过，不要在普通开发测试中设置 `DEEPSUKI_TEST_QSIGN_URL`。这套开发产物使用所选工具链与依赖前缀，不当作正式 Release 包。

[mcpp PR 检查](../.github/workflows/mcpp.yml) 在 Linux x64、ARM64 和 Windows x64 上构建两个 CLI，执行 probe、config、management、onebot_message 四组 Python 集成测试。最后一组仅用本地模拟签名和 MSF 对端。Linux 另用真正的 C17 消费者链接本次静态库；日常 Catch2 和模块增量探针只在 Linux x64 跑，手动运行可增加 ARM64 Catch2。Windows x64 检查 PE 架构和 DLL 导入。Windows ARM64 使用原生 mcpp + 可验证的 Arm MinGW GCC 17 快照，普通 PR 构建纯 C 消费者和两个 CLI，运行 C 接口和四组集成测试；手动运行工作流执行完整 mcpp 测试，打包流程执行 ABI、集成和解包回环验证。

用以下命令复现：

```sh
mkdir -p build
mcpp build --release --strict --message-format json > build/mcpp.jsonl &&
  python3 scripts/test_mcpp_integration.py build/mcpp.jsonl
python3 scripts/test_mcpp_abi.py build/mcpp.jsonl  # 原生 Linux GNU 或 Windows ARM64 GNU
```

脚本只使用本次构建报告里的程序路径和启动环境，不从 `target/` 猜测版本或架构。报告包含本机路径，不提交。

`mcpp why toolchain` 可查看选中的工具链。`mcpp build --configure-only` 可在不编译主程序的情况下更新 `target/compile_commands.json`；mcpp 仍可能需要先编译 `build.mcpp`。

## 构建缓存与候选包

`-j auto` 由 mcpp 按 CPU 和可用内存安排任务。各目标的任务摘要从当次报告列出主构建耗时、unit cache 命中数和重编译数；扫描和计时数据完整时再列出接口导入链。CI 只复用 mcpp 的依赖、索引和内容寻址编译缓存，不直接复用整个 `target/`。

[Release](../.github/workflows/release.yml) 直接调用日常构建工作流，手动候选与标签发布没有单独的后端选项。每个任务只编译一次 QQNT，在同一任务里复制并检查本次构建的程序，解包后运行回环测试。不要直接分发 `target/` 里的程序。

| 目标 | 开发 CI 和 Release 共用的构建及缓存 |
| --- | --- |
| Linux x64、ARM64 | [QQNT mcpp](../.github/workflows/mcpp.yml)：Ubuntu 24.04、`mcpp` 托管的 `llvm@latest`（Clang + `libc++` + `lld` + `libunwind`）、系统 `glibc@system`，静态链接 C++/unwind 运行库和核心依赖。mcpp 缓存按架构及工具环境隔离，Trantor 和 SILK 使用同一 `clang++ -stdlib=libc++` 编译并共用依赖缓存。只从打包副本移除 RPATH。 |
| Windows x64 | 同一 mcpp 工作流，使用 MSYS2 `CLANG64` 的 Clang/`libc++`/`lld` 和静态库，不走 vcpkg。Trantor 和 SILK 分别缓存，只在软件包指纹、源码摘要及构建脚本一致时复用。 |
| Windows ARM64 | [QQNT mcpp](../.github/workflows/mcpp.yml)：原生 Windows ARM64 mcpp bundle + `mstorsjo/llvm-mingw`（UCRT/Clang/`libc++`/`lld`），目标为 `aarch64-windows-gnu`；Trantor/SILK 用同一 `clang++ -stdlib=libc++` 生成前缀，OpenSSL、zlib、c-ares 等静态目标库暂由 ABI 对齐的 vcpkg 提供。mcpp 编译单元缓存按 mcpp bundle、LLVM ABI、配置和提交滚动保存。 |

GitHub 将 PR 缓存限定在该 PR。`main` 上构建输入改变时，日常 CI 写入默认分支缓存，后续 PR 和发布可读取。工具链更新或缓存过期后，可手动在 `main` 运行对应 CI。缓存未命中时从源码构建，不从其他 PR 取可执行文件。没有独立预热工作流。

## mcpp 原生依赖评估

以下是 Linux x86-64/glibc 的供应选择与验证记录，不是工具链版本要求。实测使用 mcpp `2026.12.18.1`、GCC `16.2.0`、`mcpplibs` 索引快照 `973562ab`。可用 `mcpp search <名称>` 对照当前索引。

| 依赖 | 来源和测试结果 | 选择依据 |
| --- | --- | --- |
| nlohmann/json | `nlohmann.json` 解析到 3.12.0。两个翻译单元用包内 `single_include` 传递并读写 `ordered_json`，文件跟踪未读取系统 JSON 头。 | 使用包内头，保留 `#include`。混用 `import nlohmann.json;` 的探针在字符串比较和 `typeinfo` 处编译失败。跨单元须统一版本和 ABI 宏。 |
| Catch2 | `compat.catch2` 解析到 3.15.2，`main` 特性提供测试入口，按目标工具链编译源码。 | 只作开发依赖，不能再链接系统 `Catch2Main` / `Catch2`，也不能混用不同 Windows CRT 的产物。 |
| Trantor | 该索引未找到 Trantor。沿用发布脚本校验的 1.5.28 源包，编译为静态库。 | 保留显式前缀，统一 C++ ABI、TLS 和 DNS 库。宿主 OpenSSL 4.1.1 下，第三方 `-Werror` 拒绝弃用的 `X509_check_host`，只在实验中为 Trantor 加 `-Wno-error=deprecated-declarations`。 |
| OpenSSL | 系统 `libssl.so.4` / `libcrypto.so.4`；索引 `compat.openssl` 为 3.5 系列，使用 Configure / Make。 | 不单独改用 3.x，避免和 Trantor 引入不同主版本。 |
| c-ares | 系统 1.34.9（`libcares.so.2`）；索引 `compat.c-ares` 为 1.34.5 静态源码。 | 保留与 Trantor 一致的供应；Windows 静态链接要匹配 `CARES_STATICLIB`。 |
| zlib | 系统 1.4（`libz.so.1`）也由 `libcrypto.so.4` 引入。索引有 zlib 1.3.2 源码描述。 | 保持同一套头和库，不混入第二份静态实现，也不把 zlib-ng 当作已验证的替代。 |

**复验**：使用不含 JSON 和 Catch2 的依赖前缀，在新的源码目录运行上面的 Release 构建、Python 集成和 `mcpp test`。检查 `target/compile_commands.json` 中业务源文件是否使用包内 JSON 头、测试是否使用包内 Catch2。`build.mcpp` 不再手动链接 `Catch2Main` / `Catch2`。实测版本生成的 `mcpp.lock` 只记录本次普通依赖解析，不固定下次解析，也不记录开发依赖，因此作为本地产物忽略。

基于 `6dde28f` 的空 `target/` 副本只为 Trantor 设置额外前缀，复用已校验的包缓存。84 条项目编译命令使用包内 JSON，28 条测试命令使用包内 Catch2。Catch2 123 通过、1 外部服务跳过，Python 集成 7 + 3 + 9 通过，离线增量探针 11 → 21 → 22。此前在 `83510f8` 副本中额外使用 bubblewrap 隔离时，`build.mcpp` 控制进程提前退出；这不是普通构建要求，未验证该隔离模式或其他目标 ABI。

## 更新版本

日常只运行 `python3 scripts/qqnt_version.py check`。发布准备时按[版本和发布规则](versioning.md)先预览，再用同一工具同步 `kFrameworkVersion` 和 `mcpp.toml`。镜像或 `v*` 标签不一致时，在调用构建工具前退出。

## 验证命名模块

`mcpp.toml` 发现 `qqnt/include/`、`qqnt/src/` 下的 `.cppm` 接口和 `qqnt/src/` 下的 `.cpp` 实现。库入口 [qqnt.cppm](../qqnt/src/qqnt.cppm) 目前只公开 `deepsuki::qqnt::kFrameworkVersion`；定义仍来自 `version.hpp`，没有复制版本号。根模块不重导出业务 API。原来包含 Session、Runtime、OneBot、Milky、管理配置、SSO、签名和登录 `.hpp` 的 C++ 消费者需改用命名模块；C 消费者仍只包含 `deepsuki/qqnt/native/qqnt_api.h`。

按所用类型导入，以下是组装 OneBot 端点的常用接口：

```cpp
import std;
import deepsuki.qqnt.session.bot_session;
import deepsuki.qqnt.runtime.bot_client;
import deepsuki.qqnt.onebot11.config;
import deepsuki.qqnt.onebot11.server;
```

只处理二维码状态时用 `deepsuki.qqnt.session.qr_login_state`；订阅消息时另导入 `runtime.bot_client_callbacks` 和 `protocol.message_types`（同一 `deepsuki.qqnt.` 前缀）。Milky 入口是 `milky.server`。协议编码与适配器转换不放进 Runtime。使用 JSON、Trantor 或 Catch2 的消费者先包含第三方头，再导入模块。

两个 CLI 的 `main` 分别放在 `qqnt/tools/qqnt_onebot.cpp`、`qqnt/tools/qqnt_probe.cpp`。各自的实现放在 `tools/onebot/` 和 `tools/probe/`，不互相调用。新增 `.cpp` 时，mcpp 通过包级 `sources` 发现，CMake 则要加入对应的 `add_executable`。当前 mcpp 构建会将两组辅助实现都链接进两个程序，不能假定另一组符号已被裁剪。

编解码按需导入 `deepsuki.qqnt.codec.` 下的 `wire`、`mini_proto`、`tlv`、`sso`、`service_frame`；密码库适配按需导入 `deepsuki.qqnt.crypto.` 下的 `hash`、`tea`、`secp192k1`。例如 `service_frame` 只在实现中导入 `wire` 和 `tea`，业务层拿到帧类型不必导入加密实现。OpenSSL 和 zlib 头不进入这些接口。

声明只在 `.cppm` 接口，实现只在对应的 `.cpp`。旧翻译单元使用同名 `.hpp` 过渡，它只负责安排头文件顺序并导入模块，不再文本包含 `.cppm`。混合迁移期间先写所有传统头，再导入模块（包括这种过渡头），避免 GCC 在 `import std` 后重新声明标准库类型。

基础设施也按职责导入：`deepsuki.qqnt.device_identity`、`deepsuki.qqnt.platform.profile`、`deepsuki.qqnt.logging.event_log`、`deepsuki.qqnt.logging.console_logger`、`deepsuki.qqnt.util.qr_code` 和 `deepsuki.qqnt.util.saturating_u32`。控制台不重导出事件日志；使用 `snapshot()` 的消费者需先包含 `<nlohmann/json.hpp>`。二维码的编码、布阵与渲染细节不导出。

网络组件在 `deepsuki.qqnt.net.` 下分别导入。只需要 URL、表单解析和 `AsyncHttpResponse` 时用 `http`，该接口不依赖 Trantor。服务端请求与 WebSocket 帧分别用 `http_server`、`websocket`。`async_http` 和内部的 `http_response_reader` 共用 `http` 的值类型，读取器不依赖请求生命周期。`resource_loader` 只在实现中导入 `async_http`；备用 DNS 使用内部的 `backup_dns`。旧的 `http_ws_util.hpp` 只为原有调用方保留。

业务按需导入 `deepsuki.qqnt.` 下的 `msf.msf_client`、`highway.frame`、`highway.uploader`。连接持有候选地址和定时器，事件循环由调用方提供；上传任务逐帧推进，预算和地址策略是内部模块。协议服务导入 `protocol.` 下的 `group_operations`、`social_ops`、`system_services`、`rich_media` 或 `qzone`。仅处理 OIDB 信封用 `protocol.oidb`，获取上传端点用 `protocol.highway_session`，不再引入设备、登录或群管理接口。置顶、戳一戳和表情回应归 `social_ops`。

部分接口被传统头传递使用。它们在全局模块片段放置所需的库头，相应 `.hpp` 在导入前先包含这些头，避免混合构建时 GCC 重复声明标准库类型。实现单元用 `import std;`，平台宏和第三方 C 头留在全局模块片段。新模块消费者直接 `import`，不要再叠加同名兼容头。见 [独立消费者测试](../qqnt/tests/test_modules.cpp)。

准备好 mcpp 本机工具链后，可在仓库根目录运行：

```sh
python3 scripts/check_mcpp_modules.py
```

脚本把真实清单、版本和饱和转换模块、测试夹具复制到临时目录，不使用业务链接脚本或外部服务。它离线解析清单中的普通依赖，请先完成一次 `mcpp build`。严格构建后首次输出 `probe=11`，只改实现后为 `21`，再改接口常量后为 `22`。该检查不替代完整构建和 Catch2 测试。

正式 CMake 目标始终使用命名模块。使用能自动发现标准库模块元数据的工具链（[CMake 的 `import std` 支持](https://cmake.org/cmake/help/latest/manual/cmake-cxxmodules.7.html#import-std-support)，CMake 4.5 起、Ninja），并准备上面的第三方库。在新的构建目录运行：

```sh
cmake -S . -B build/qqnt-modules -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++
cmake --build build/qqnt-modules
ctest --test-dir build/qqnt-modules --no-tests=error --output-on-failure
```

`DeepSuki::QQNT` 公开模块文件集；[测试消费者](../qqnt/tests/test_modules.cpp) 在另一个目标中导入 `std` 和 `deepsuki.qqnt`。缺少标准库模块元数据时配置会失败，不回退到头文件。

以下独立 CMake 工程使用相同的模块、实现和消费者。它需要能在 C++26 下扫描模块并提供 `import std;` 的 CMake、生成器和标准库组合，不改变主工程最低要求：

```sh
cmake -S scripts/module_probe -B build/module-probe -G Ninja
cmake --build build/module-probe
ctest --test-dir build/module-probe --no-tests=error --output-on-failure
```

[工具链要求与回滚](cpp26.md)适用于两条构建路径。不要追加第二个 `-std` 参数。

## 启用 mcppls（C++ LSP）

- **VS Code / VSCodium：**在工作区安装推荐的 **mcpp** 和 **mcpp-language-server** 扩展。前者处理构建，后者负责诊断、跳转、悬停和补全。只让一个 C++ 语言服务接管工作区，避免与 clangd 扩展或 C/C++ IntelliSense 重复诊断。使用私有依赖前缀时，从已设置 `DEEPSUKI_MCPP_PREFIX` 的环境启动编辑器。
- **Neovim / 其他编辑器：**按 [mcppls 的编辑器指南](https://github.com/Sunrisepeak/mcpp-language-server/blob/main/docs/10-editors.md) 安装插件，或将 `mcppls serve` 注册为 C++ 的 stdio LSP，工作区根为本仓库。用 `mcpp emit build-database --strict --offline -o target/model.json` 检查离线解析。若缺少 `compat.catch2` 或日志显示 `source inferred`，先执行上面的准备命令，再让 LSP 重载项目。

从 mcpp 构建时，mcppls 优先读 `mcpp emit build-database`（日志 `source mcpp`），包括项目源码、测试和 `build.mcpp` 的模块信息。工作区默认离线探测；第一次使用时请在终端准备依赖和工具链，不由编辑器下载。

如果只使用 CMake，也可以保留 mcppls。先导出 CMake 的编译数据库，再在编辑器工作区设置 `"mcppls.buildDiscovery.providers": ["cmake"]`（通用客户端启动参数：`--build-discovery-providers cmake`）：

```sh
cmake -S . -B build -G Ninja -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
```

旧目录如使用了不同生成器或工具链，换新目录并更新编辑器的数据库路径。不要把生成的数据库、绝对路径或工具链缓存提交到 Git。

### 复查跨模块编辑

以下是两个互不影响的最小工作区。它们都导入当前项目的 `deepsuki.qqnt`，但不需要安装 Trantor 或 Catch2。使用新的输出目录，避免语言服务误选父目录的工程或复用另一编译器、语言标准和目标 ABI 的模块缓存。下面的命令从仓库根目录执行。

**mcpp**：准备好本机工具链后，`--prepare` 仅执行初始离线构建并保留目录，不做增量改写，也不覆盖已有目录。

```sh
python3 scripts/check_mcpp_modules.py --prepare build/lsp-mcpp &&
(cd build/lsp-mcpp && mcppls check --root . qqnt/tools/qqnt_probe.cpp)
```

**CMake**：使用已提交的探针快照，在独立项目根下生成编译数据库。

```sh
(
  set -e
  mkdir -p build
  mkdir build/lsp-cmake
  git archive HEAD qqnt/src/qqnt.cppm qqnt/src/util/saturating_u32.cppm qqnt/include/deepsuki/qqnt/version.hpp scripts/module_probe | tar -x -C build/lsp-cmake
  cd build/lsp-cmake/scripts/module_probe
  cmake -S . -B build -G Ninja -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
  cmake --build build
  mcppls check --root . main.cpp
)
```

`mcppls check` 应分别报告 `mcpp` 与 `cmake`，而不是只找到通用 `compile-commands`。它不能替代下面的编辑验证：

1. 分别以两个 `cd` 的目标目录为工作区根，打开对应的 `qqnt/tools/qqnt_probe.cpp` 和 `main.cpp`。等模块准备完成后再判断诊断；首次索引时可能短暂报找不到模块。
2. 对 `deepsuki::qqnt::kFrameworkVersion` 请求定义、悬停与补全。应能定位到 `qqnt.cppm` 的导出或 `version.hpp` 的定义，悬停应含类型和声明，输入 `kFr` 时应有完整符号候选。
3. 仅在编辑缓冲区将名称改为 `kFrameworkVersion_broken`，确认出现成员不存在的诊断；撤销后诊断应消失。不要在真实业务文件中制造错误。
