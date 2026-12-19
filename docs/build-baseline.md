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

## 消息协议模块迁移前后的回环对照

对比从 [d959549](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50469173720) 和 [03624cd](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50477820473) 下载的 Linux x86-64 主程序归档。校验各自构建记录的 SHA-256，两版 `--help` 输出相同。使用相同的 Ubuntu GCC 16.0.1 实验版、Trantor 和依赖基线，剥离后分别为 13,396,408 和 13,408,696 字节。

在同一台 Linux x86-64 主机用 `unshare -Urn` 仅启用回环网卡，Python 测试进程固定在逻辑 CPU 2，主程序所有线程固定在 CPU 4。复用 [OneBot 进程测试](../qqnt/tests/test_onebot_message_integration.py) 的群消息用例：每次发一条带中文和 CQ 转义的消息，模拟签名、MSF 确认，再通过数组和 CQ 两个端点分别查询，检查路由、内容和回执。计时包括 Python 模拟对端与断言，不含注册及进程启动。10 组交替先后顺序，每版每组新启进程，预热 20 次后用单调时钟测 2,000 次。

| 版本 | 成功次数（不含预热） | 中位数（ms） | P95（ms） |
| --- | ---: | ---: | ---: |
| `d959549` | 20,000 / 20,000 | 0.391 | 0.491 |
| `03624cd` | 20,000 / 20,000 | 0.391 | 0.506 |

中位数按表中精度相同，P95 增加约 0.015 ms。另一次每组 1,000 次的隔离复核中，两版也全部通过，P95 分别为 0.482 和 0.501 ms。未隔离时两轮并行压测曾在新旧程序上分别遇到本机 TCP 连接超时，原因未定位，未计入以上串行数据。在仅有回环网卡的命名空间内重跑两组并行压测，每组新旧版本各 20,000 次全部通过。这只验证了上述回环场景，不能推出高并发容量、真实 QQ 服务延迟或整体性能提升。
