# 使用 mcpp 开发 DeepSukiQQNT

这是一个可选的 mcpp 开发入口。`mcpp` 直接编译 `qqnt/src`、`qqnt_onebot` 和 `qqnt_probe`，不调用 CMake 构建主程序。两套构建共用源码，分别写入 `target/` 和 `build/`；现有 CMake、Docker、完整 CTest 集成测试和发布流程不变。

## 构建、运行与测试

安装 [mcpp](https://github.com/mcpp-community/mcpp/releases)，用 `mcpp --version` 确认不是同名 C 预处理器。项目不锁定 mcpp、mcppls 或编译器版本，由 mcpp 选本机的默认工具链，也可用 `--toolchain` 或 `--target` 显式选择。工具链需要支持项目使用的 C++23 和 `build.mcpp` 的模块接口；准备好工具链后可使用 `mcpp --offline ...`。

依赖与 CMake 开发构建相同：OpenSSL、zlib、nlohmann_json、c-ares、Trantor，以及仅为测试所需的 Catch2。`DEEPSUKI_MCPP_PREFIX` 接受一个或多个以分号分隔的安装前缀（每个前缀下使用 `include/`、`lib/` 或 `lib64/`），可复用已安装的开发库：

| 目标 | 依赖准备 |
| --- | --- |
| Linux | 本机 glibc 构建会检查系统开发库目录，也可显式设置前缀。其他 ABI 或交叉目标使用目标自己的依赖前缀。 |
| macOS | 指向各依赖的安装前缀，例如 Homebrew 的 `brew --prefix <包名>`，或统一的安装前缀。依赖应面向相同架构和 C++ ABI。 |
| Windows | 指向为目标准备的**静态**开发库。MSVC/clang-cl ABI 可用 vcpkg 的静态库前缀（CRT 须与所选工具链一致）；MinGW 使用 MinGW 的静态库，不能混用 MSVC 库。PowerShell 中用 `$env:DEEPSUKI_MCPP_PREFIX = 'C:/path/to/deps'` 设置。 |

交叉编译时不要给目标传入宿主机的 C/C++ 库。例如可为 `x86_64-windows-gnu` 准备 MinGW 前缀，再运行 `mcpp build --target x86_64-windows-gnu`。

```sh
export DEEPSUKI_MCPP_PREFIX="$HOME/.local/deepsuki-deps"  # 仅在依赖装在这里时设置
mcpp build --strict                                  # 默认 dev，带调试信息、增量构建
mcpp build --release --strict                        # 优化构建
mcpp run --release qqnt_onebot -- --help              # 不连接 QQ，不写配置
mcpp run --release qqnt_probe -- --help
mcpp test --profile release --timeout 90              # 运行原有 Catch2 套件
```

`mcpp test` 自动启用 `catch2` 特性，并把现有 C++ 测试链接为一个 Catch2 程序。它不会运行 CTest 的 Python 集成测试。真实签名服务测试默认跳过，不要在普通开发测试中设置 `DEEPSUKI_TEST_QSIGN_URL`。这套开发产物使用所选工具链与依赖前缀，不当作正式 Release 包。

`mcpp why toolchain` 可查看选中的工具链。`mcpp build --configure-only` 可在不编译主程序的情况下更新 `target/compile_commands.json`；mcpp 仍可能需要先编译 `build.mcpp`。

## 启用 mcppls（C++ LSP）

- **VS Code / VSCodium：**在工作区安装推荐的 **mcpp** 和 **mcpp-language-server** 扩展。前者处理构建，后者负责诊断、跳转、悬停和补全。只让一个 C++ 语言服务接管工作区，避免与 clangd 扩展或 C/C++ IntelliSense 重复诊断。使用私有依赖前缀时，从已设置 `DEEPSUKI_MCPP_PREFIX` 的环境启动编辑器。
- **Neovim / 其他编辑器：**按 [mcppls 的编辑器指南](https://github.com/Sunrisepeak/mcpp-language-server/blob/main/docs/10-editors.md) 安装插件，或将 `mcppls serve` 注册为 C++ 的 stdio LSP，工作区根为本仓库。`mcppls model --root . --export s1` 可查看当前工作区的构建模型。

从 mcpp 构建时，mcppls 优先读 `mcpp emit build-database`（编辑器状态显示 **L1**），包括项目源码、测试和 `build.mcpp` 的模块信息。工作区默认离线探测；第一次使用时请在终端准备依赖和工具链，不由编辑器下载。

如果只使用 CMake，也可以保留 mcppls。先导出 CMake 的编译数据库，再在编辑器工作区设置 `"mcppls.buildDiscovery.providers": ["cmake"]`（通用客户端启动参数：`--build-discovery-providers cmake`）：

```sh
cmake -S . -B build -G Ninja -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
```

如果已有 `build/`，使用它现有的生成器与工具链参数；编译数据库导出需要 Ninja 或 Makefiles。不要把生成的数据库、绝对路径或工具链缓存提交到 Git。
