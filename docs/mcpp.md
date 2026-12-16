# 使用 mcpp 开发 DeepSukiQQNT

这是一个可选的 **Linux x86-64 / glibc 本机开发**入口。`mcpp` 直接编译 `qqnt/src` 和两个命令行程序，不调用 CMake 构建主程序。Windows、ARM64、交叉编译、发布打包以及完整的 CTest 集成测试仍使用现有 CMake 工作流。两者共用源码，各自使用 `target/` 和 `build/`，不覆盖彼此的产物或编译数据库。

## 构建、运行与测试

安装 [mcpp](https://github.com/mcpp-community/mcpp/releases) **2026.12.13.2 或更新版本**，用 `mcpp --version` 确认不是同名的 C 预处理器。项目固定使用 GCC 16.1.0，首次构建时 mcpp 会准备工具链；准备完成后可以给命令加 `mcpp --offline ...`。

依赖与 CMake 开发构建相同：OpenSSL、zlib、nlohmann_json、c-ares、Trantor 1.5.28；只有运行测试时才需要 Catch2 3。可以使用发行版的开发包，或者复用自己安装的本机依赖前缀。`build.mcpp` 查找标准的系统目录；若 Trantor 或 Catch2 等装在私有位置，设置 `DEEPSUKI_MCPP_PREFIX` 为包含 `include/` 和 `lib/`（或 `lib64/`）的绝对路径。例如：

```sh
export DEEPSUKI_MCPP_PREFIX="$HOME/.local/deepsuki-deps"  # 仅在依赖装在这里时设置
mcpp build --strict                                  # 默认 dev，带调试信息、增量构建
mcpp build --release --strict                        # 优化构建
mcpp run --release qqnt_onebot -- --help              # 不连接 QQ，不写配置
mcpp run --release qqnt_probe -- --help
mcpp test --profile release --timeout 90              # 运行原有 Catch2 套件
```

`mcpp test` 自动启用 `catch2` 特性，并把现有 C++ 测试链接为一个 Catch2 程序。它不会运行 CTest 的 Python 集成测试。真实签名服务测试默认跳过，不要在普通开发测试中设置 `DEEPSUKI_TEST_QSIGN_URL`。这套开发产物使用本机共享库与 mcpp 工具链，不当作可分发的 Release 包。

`mcpp why toolchain` 可查看选中的工具链。`mcpp build --configure-only` 可在不编译主程序的情况下更新 `target/compile_commands.json`；mcpp 仍可能需要先编译 `build.mcpp`。

## 启用 mcppls（C++ LSP）

下面的配置已用 mcppls 0.25.0 验证。

- **VS Code / VSCodium：**在工作区安装推荐的 **mcpp** 和 **mcpp-language-server** 扩展。前者处理构建，后者负责诊断、跳转、悬停和补全。只让一个 C++ 语言服务接管工作区，避免与 clangd 扩展或 C/C++ IntelliSense 重复诊断。使用私有依赖前缀时，从已设置 `DEEPSUKI_MCPP_PREFIX` 的环境启动编辑器。
- **Neovim / 其他编辑器：**按 [mcppls 的编辑器指南](https://github.com/Sunrisepeak/mcpp-language-server/blob/main/docs/10-editors.md) 安装插件，或将 `mcppls serve` 注册为 C++ 的 stdio LSP，工作区根为本仓库。`mcppls model --root . --export s1` 可查看当前工作区的构建模型。

从 mcpp 构建时，mcppls 优先读 `mcpp emit build-database`（编辑器状态显示 **L1**），包括项目源码、测试和 `build.mcpp` 的模块信息。工作区默认离线探测；第一次使用时请在终端准备依赖和工具链，不由编辑器下载。

如果只使用 CMake，也可以保留 mcppls。先导出 CMake 的编译数据库，再在编辑器工作区设置 `"mcppls.buildDiscovery.providers": ["cmake"]`（通用客户端启动参数：`--build-discovery-providers cmake`）：

```sh
cmake -S . -B build -G Ninja -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
```

如果已有 `build/`，使用它现有的生成器与工具链参数；编译数据库导出需要 Ninja 或 Makefiles。不要把生成的数据库、绝对路径或工具链缓存提交到 Git。
