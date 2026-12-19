# C++26 迁移与回滚

## 本次切换了什么

切的是 QQNT 开发构建的语言模式，不是协议版本。用一套源码编译静态库、`qqnt_onebot`、`qqnt_probe` 和 Catch2 测试。没有改配置文件格式、公开 C 接口、发布标签或运行时依赖。

| 入口 | 默认 | 强制 C++26 | 回到 C++23 |
| --- | --- | --- | --- |
| CMake | 若当前 CMake 和工具链声明 `cxx_std_26` 就选 26，否则选 23 | `-DCMAKE_CXX_STANDARD=26` | `-DCMAKE_CXX_STANDARD=23` |
| `scripts/build_release.py` | 23 | 在原命令后加 `--cxx-standard 26`，只传给 QQNT | 不加参数或显式传 23 |
| `deploy/qqnt/Dockerfile` | 23 | 构建时加 `--build-arg DEEPSUKI_CXX_STANDARD=26` | 去掉该参数并重新构建 |
| mcpp / mcppls | 26 | `mcpp build --strict` | 改用 CMake 的 23 构建和对应的编译数据库 |

将不同编译器、标准模式和 ABI 分到独立构建目录。不要用全局 `CXXFLAGS=-std=...` 覆盖 CMake，也不要把不同版本编出的对象文件混用。现有兼容构建仍需 CMake 3.25+，严格 26 建议从 CMake 3.31.6 和 GCC 14 或 Clang 19 + libstdc++ 14 开始。第三方依赖准备见 [README](../README.md)；这里不需要真实账号或外部服务。

```sh
cmake -S . -B build/cxx26 -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_STANDARD=26 -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build/cxx26 -j2
ctest --test-dir build/cxx26 --output-on-failure --no-tests=error -E '^qsign_auth$'
```

对照组把两个 `26`（目录和标准）改成 `23`，后两条命令使用对应目录。若使用 Clang，请在第一次配置前选定 `CC=clang-19`、`CXX=clang++-19`。用 mcppls 检查兼容构建时，按 [mcpp 文档](mcpp.md) 选择 CMake 编译数据库并指向对应的构建目录。

## 为什么不是改一个数字

- 基线 [根 CMakeLists.txt:3–5](https://github.com/xiaojiang233/DeepSukiQQNT/blob/e5079c2d795ae120e0748dede9fe161a6342ba71/CMakeLists.txt#L3-L5) 固定 23，且 [qqnt/CMakeLists.txt:64](https://github.com/xiaojiang233/DeepSukiQQNT/blob/e5079c2d795ae120e0748dede9fe161a6342ba71/qqnt/CMakeLists.txt#L64) 独立声明公开最低要求。现在两处共用选定值；`CXX_STANDARD_REQUIRED` 开启，扩展关闭。显式选 26 后若无法识别或编译探针失败，配置直接报错，不会把 23 的结果算成 26。
- [CMake 属性](https://cmake.org/cmake/help/latest/prop_tgt/CXX_STANDARD.html) 从 3.25 起能表达 26，不等于那一版知道每个编译器的参数。对照 CMake 3.31.6 的 [GNU](https://github.com/Kitware/CMake/blob/v3.31.6/Modules/Compiler/GNU.cmake#L259-L263) 与 [Clang](https://github.com/Kitware/CMake/blob/v3.31.6/Modules/Compiler/Clang.cmake#L192-L203) 实现。实测同一 GCC 14.2，CMake 3.25.2 默认配置选 23、显式 26 失败；3.31.6 默认选 26。传 20 会被项目拒绝。
- 语言开关和标准库能力分开验证。[GCC](https://gcc.gnu.org/projects/cxx-status.html) 和 [Clang](https://clang.llvm.org/cxx_status.html) 的状态表按提案分列。配置会实际编译 `std::expected`、`std::span`，并检查 26 的语言宏高于 202302L；选中模式后探针不通过会报错，需更换标准库或主动切换兼容构建。Clang + libstdc++ 与 Clang + libc++ 不是同一覆盖项。
- [MSVC](https://learn.microsoft.com/en-us/cpp/build/reference/std-specify-language-standard-version) 用 `_MSVC_LANG` 判别。编译器的 `/std:c++latest` 会随版本变，不能作为完整 C++26 合规证明。Windows CI 目前只做预览模式的头文件编译和运行，不能替代 MSVC 工程构建以及 ARM64 验证。
- [发布脚本原入口](https://github.com/xiaojiang233/DeepSukiQQNT/blob/e5079c2d795ae120e0748dede9fe161a6342ba71/scripts/build_release.py#L268-L279) 分两次配置 Trantor 和 QQNT。只对第二次配置选择标准，保留 vcpkg、CRT、静态链接及打包检查。Docker 同样只切 QQNT，不改变 Trantor 的编译模式。

## 首个实际应用：保留原有的整数饱和语义

[媒体文件大小](https://github.com/xiaojiang233/DeepSukiQQNT/blob/e5079c2d795ae120e0748dede9fe161a6342ba71/qqnt/src/protocol/rich_media.cpp#L111-L113) 和 [分页页号](https://github.com/xiaojiang233/DeepSukiQQNT/blob/e5079c2d795ae120e0748dede9fe161a6342ba71/qqnt/src/onebot11/server.cpp#L1737) 以前都先截到无符号 32 位最大值再转换。现在共用 [saturatingU32](../qqnt/src/util/saturating_u32.cppm)，按标准库特性宏而非编译器版本选择：

| `__cpp_lib_saturation_arithmetic` | 实现 |
| --- | --- |
| ≥ 202603L | [新名 `std::saturating_cast`](https://eel.is/c++draft/numeric.sat)，见 [libstdc++ 的宏](https://github.com/gcc-mirror/gcc/blob/master/libstdc%2B%2B-v3/include/bits/version.h) |
| ≥ 202311L 且 < 202603L | 早期草案 `std::saturate_cast`，本次 libstdc++ 14 走此路径 |
| 没有或更早 | 显式上限判断，兼容 C++23 |

新用例覆盖 0、上限前一位、上限、上限加一、64 位最大值，并有编译期断言。这里没有把“溢出即拒绝”的长度字段换成饱和转换；例如 [TLV 长度校验](../qqnt/src/codec/tlv.cpp) 必须继续拒绝不可表示的数据。宏 202603L 分支需要较新标准库单独验证。

## 验证矩阵

Linux x86-64，Debian 13、CMake 3.31.6、Ninja、libstdc++ 14、Trantor 1.5.28、Catch2 3.7.1。构建类型 Release，本地为控制资源使用 `-O1 -DNDEBUG`；CI 使用生成器默认 Release 优化。

| 组合 | 编译数据库 | QQNT CTest |
| --- | --- | --- |
| GCC 14.2 / 23 | 63 个 .cpp 均为 `-std=c++23` | 101 通过，1 跳过 |
| GCC 14.2 / 26 | 63 个 .cpp 均为 `-std=c++26` | 101 通过，1 跳过 |
| Clang 19.1.7 / 26 | 63 个 .cpp 均为 `-std=c++26` | 101 通过，1 跳过 |

跳过项需要显式设置外部服务；独立的 `qsign_auth` 不在这组测试范围。这里的测试包含回环模拟和 CLI 集成，不代表真实网络验收。另以模拟子进程检查发布脚本两种选项的参数传递，没有生成发布包。不能据此推断 Windows、ARM64、Docker 镜像、mcpp 或 libc++ 已验收。

## 后续顺序和放行标准

1. **本 PR：先双轨。** [只读 CI](../.github/workflows/cxx-compat.yml) 逐个核对编译数据库中的语言参数，拒绝重复或错误的标准选项；Linux 做三组构建和 CTest，Windows 做头文件冒烟测试。CI 不写 Release。检查实际运行结果，不把已提交工作流等同于已通过。
2. **下一轮：补生产矩阵。** 对 Windows x64 / ARM64、Linux x64 / ARM64 分别生成不发布的候选包。保留原有动态依赖扫描，核对二进制架构、`--help`、临时目录初始化与配置检查；交叉编译产物须在对应架构另跑。新增支持 202603L 宏的库、libc++、mcpp 三组验证，包括模块缓存重建和语言服务。CI 分开跑 ASan+UBSan 与 TSan，重复断连、取消、资源队列满载和退出测试。任何新增告警先定位，不靠切标准掩盖。
3. **再做特性试点。** [读取池](../qqnt/src/net/resource_loader.cpp) 固定两线程、队列上限八项，先测排队时间、取消与退出耗时，不直接替换为执行器；[长消息](../qqnt/src/protocol/long_msg.cpp) 只展示前四条预览，但总条数另有用途，若试用定容容器只缓存预览，不能截断总数。[ProtoReader](../qqnt/src/codec/mini_proto.cpp) 需要保留失败返回契约，不能把已有长度检查直接替换为抛异常的访问。每个试点单独比较序列化字节、CPU、峰值 RSS、延迟分位数与产物体积。
4. **最后切生产默认值。** 同一提交的两条构建线连续两次通过四平台验证且没有不可解释的行为或性能差异，再单独提交 PR 切发布脚本和 Docker。mcpp 的开发默认值不代表发布默认值。保留至少一个发布周期的 23 选项。回滚时选 23、换空构建目录、复用同一批依赖重建，不改用户数据或账号配置。

## 第二轮：有界解析和组帧

- `qqnt/src/codec/mini_proto.cpp` 使用 C++26 的 [`std::span::at()`（P2821R5）](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2023/p2821r5.html)。库未提供时沿用经过边界判断的下标。两种模式都保留手工检查，不把不完整输入变成异常。解码游标只在校验成功时提交；无效值与正常 EOF 区分，失败后也不能把残余内容当成下一字段。
- `qqnt/src/highway/frame.cpp` 先核对声明长度并完整验证头部，再拷贝正文；空头仍然合法。发送组帧复用不变的元数据，只重写序号、偏移、长度和当前分块摘要。空文件、尾块不足、默认块大小的输出保持一致。此处尚未改为流式上传，也未将摘要工作迁出事件循环。
- 相同 GCC 14.2 C++26 Release 参数（`-O2`）下，以合成 16 MiB 缓冲、64 KiB 切块重复运行四次，组帧结果均为 256 帧、整体散列一致。计量期间 C++ `operator new` 调用从 7,689 降到 6,406（约 16.7%），不含 C 库分配。这个对照不能证明端到端提速或峰值内存下降。

### 预发布工具链

Ubuntu 24.04 的 [`g++-14` 更新包](https://packages.ubuntu.com/en/noble-updates/g%2B%2B-14) 有 x86-64 和 ARM64 构建。若在预发布测试 Linux C++26，两个 Linux 目标都显式选 `CC=gcc-14`、`CXX=g++-14` 并隔离 vcpkg 缓存；QQNT 发布脚本传 `--cxx-standard 26`。先核对实际标准参数、静态依赖检查、架构和 CLI，再考虑发布。正常 Release 的默认仍为 C++23。

Windows 的 MSVC 预览模式冒烟测试不等于原生 C++26 构建；在 [CMake 4.5.1 的现代 MSVC 映射](https://github.com/Kitware/CMake/blob/v4.5.1/Modules/Compiler/MSVC-CXX.cmake#L31-L48) 中，显式标准最高映射到 23。因此预发布的 Windows 包继续用现有 C++23 路径，除非之后在目标编译器和标准库上验证了完整的 C++26 构建与产物。
