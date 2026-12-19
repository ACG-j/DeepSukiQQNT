# QQNT 模块迁移前的构建基线

`1c4eb39`，2026-12-18，Linux x86-64，i7-13650HX。以下是单机观测，供后续同口径复测，不是构建工具的性能排名。两个构建都使用未迁移的项目源码、C++23 和同一批第三方库。版本号仅记录本次环境。

- mcpp 2026.12.13.2，管理的 GCC 16.1，Release `-O2`，本地依赖缓存。
- CMake 4.5.1、Ninja 1.13.2，系统 GCC 16.2.1，Release `-O3`。
- 共享依赖：Trantor 1.5.28、Catch2 3.16.1、c-ares 1.34.9、OpenSSL 4.1.1、zlib 1.4、nlohmann/json 3.12.0。仅构建 Trantor 时用 `-Wno-error=deprecated-declarations` 保留 OpenSSL 弃用警告而不将其视为错误。没有改项目或发布参数。

## 测试

| 入口 | 通过 | 跳过 | 失败 |
| --- | ---: | ---: | ---: |
| mcpp 的 Catch2 程序（按用例） | 108 | 1 | 0 |
| CTest（按注册测试） | 112 | 1 | 0 |

两边均未设置 `DEEPSUKI_TEST_QSIGN_URL`，跳过同一个外部签名服务用例。CTest 额外执行 `qsign_auth`、`qqnt_management_integration`、`qqnt_probe_integration` 和 `qqnt_config_integration` 四组 Python 测试。它们通过不表示真实登录或外部服务验收。

## 两个 CLI 和静态库的构建

| 构建 | 场景 | 墙钟秒 | 进程树峰值 RSS 估算（MiB） | 编译的项目翻译单元 |
| --- | --- | ---: | ---: | ---: |
| mcpp | 干净 | 29.43 | 3142 | 49 |
| mcpp | 改实现 | 0.53 | 141 | 1 |
| mcpp | 改接口 | 3.67 | 1074 | 10 |
| CMake | 干净 | 30.77 | 3152 | 49 |
| CMake | 改实现 | 0.74 | 139 | 1 |
| CMake | 改接口 | 3.42 | 989 | 10 |

未额外剥离符号的 `qqnt_onebot` / `qqnt_probe` 分别为 mcpp 4,623,040 / 4,488,792 字节，CMake 4,879,816 / 1,179,280 字节。两边编译器、优化与链接策略不同，不据此推断运行性能。不是发布包大小。

## 复测步骤

1. 为两条路径分别准备干净的同提交源码和空输出目录。依赖及工具链已就绪，不清系统文件缓存。用同一依赖前缀设置 `DEEPSUKI_MCPP_PREFIX` 和 `CMAKE_PREFIX_PATH`。
2. CMake 先运行 `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_STANDARD=23 -DCMAKE_EXPORT_COMPILE_COMMANDS=ON`，不计配置时间。每轮分别计时 `cmake --build build -j 7 --target qqnt_onebot qqnt_probe` 和 `mcpp build --release --strict --offline -j 7`，不含测试。mcpp 命令含构建脚本执行。
3. 依次测空输出、给 `wire.cpp` 首个 `auto raw = data_.subspan(pos_);` 加 `const`、在前一步基础上给 `wire.hpp` 的 `Reader` 加公开别名 `using SizeType = std::size_t;`。每项各取一次完整观测。两条路径增量均先只编译 `wire`，再编译它及九个依赖者。
4. 用单调时钟计时，约每 100 ms 用 psutil 对构建进程及其子进程的 RSS 求和取最大值。共享页可能重复统计，短峰值可能漏采。CMake 按 Ninja 编译记录计数，mcpp 按 `.mcpp-action-starts` 的对象编译记录计数，不能只看对象时间戳（相同内容可能复用旧文件）。
5. 恢复原源码并重建，再运行 `mcpp test --profile release --timeout 90 --strict --offline` 和 `cmake --build build -j 7 && ctest --test-dir build --no-tests=error --timeout 90`。测试与测量分开。

## 统一 C++26 模块后的复测

`9edcb1d`，同一 Linux x86-64 主机。沿用上面的两个 CLI、Release、`-j 7`、不含配置和测试、每 100 ms 采样及单次观测方法。每条路径从空输出开始，先后运行，不与其他构建并行。CMake 4.5.1 / GCC 16.2.1 使用 `-O3`；mcpp 2026.12.18.1 / GCC 16.2.0 使用 `-O2` 及已缓存的依赖。`wire.cpp` 的改动不变，公开别名改在 `wire.cppm` 中添加。计数只含 QQNT 翻译单元，不含标准库模块、生成的 JSON 模块或构建脚本。

| 构建 | 场景 | 墙钟秒 | 进程树峰值 RSS 估算（MiB） | 编译的项目翻译单元 |
| --- | --- | ---: | ---: | ---: |
| mcpp | 干净 | 56.08 | 2994 | 165 |
| mcpp | 改实现 | 1.09 | 242 | 1 |
| mcpp | 改接口 | 4.46 | 1952 | 14 |
| CMake | 干净 | 56.17 | 3059 | 165 |
| CMake | 改实现 | 0.97 | 227 | 1 |
| CMake | 改接口 | 4.42 | 1591 | 14 |

两边增量重编的项目单元完全相同：只改实现仍只编译 `wire.cpp`，改接口会重编 `wire.cppm`、实现及 12 个消费者。干净构建比原基线多约 25–27 秒；期间已经拆分大量业务文件，项目翻译单元从 49 增至 165，还增加了模块扫描和 BMI 构建，不能把差额单独归因于 C++26。未剥离的 `qqnt_onebot` / `qqnt_probe` 分别为 mcpp 5,558,136 / 5,557,984 字节，CMake 5,725,392 / 1,211,888 字节。这里没有测运行时吞吐或延迟。
