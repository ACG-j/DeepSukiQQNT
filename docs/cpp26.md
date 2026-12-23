# QQNT C++26 工具链和回滚

自有 C++ 代码只维护 **C++26 + 命名模块** 一条路径。日常开发、依赖与编辑器优先用 [mcpp / mcppls](mcpp.md)，CMake、Docker 和打包共用同一份实现。第三方项目（例如 Trantor）单独配置，遵循各自的语言标准。

## 为什么选 g++

**选型顺序：C++26 → C++23 → C++20 → C++17**。先判断能否消除手写逻辑、表达所有权或减少拷贝，再检查目标平台。已有等价能力时不用为更换语法增加抽象。例如：允许截顶的字段优先用 26 的饱和转换；本批 OIDB 用 23 的 `expected::transform` 传递原错误，字节借用用 20 的 `span`，整数解析仍用 17 的 `from_chars`。某项新特性不支持就统一选较早的库接口，不降编译标准、不并行维护两份实现。

Windows ARM64 允许实验版原生 GCC 17 等工具链，不固定主版本。以 [工具链选择脚本](../scripts/setup_windows_arm_gcc.ps1) 按时间从新到旧筛选最近两个原生包，每个下载都核对 SHA-256。只有[标准库声明合并探针](../scripts/module_probe/containers_consumer.cpp)编译失败才尝试上一个快照；下载或摘要错误直接停止。分别记录探针、完整工程构建、运行测试与打包结果。只有探针通过时不能写成全部验收。

命名模块从 C++20 起就有，`import std;` 是 C++23 的标准库模块。选择 C++26 不是为了能写 `import`，而是要直接使用 `span::at` 和饱和转换。编译器、标准库和构建系统需分别验收。

| 实测环境 | 结论 |
| --- | --- |
| [Windows x64 MSVC 19.52.37032 / STL 202609](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50455358820/job/155682584163) | `/std:c++latest` 下编译 `std.ixx`，消费者能导入 `std` 并使用 `expected`。`__cpp_lib_span=202002`，`requires` 检查 `at` 为假，未定义 `__cpp_lib_saturation_arithmetic`。不满足当前项目，不能靠打开预览模式解决。 |
| Linux x86-64 GCC 16.2.1、MinGW-w64 x64 GCC 16.2 | `<version>` 提供 `__cpp_lib_span=202311L`、`__cpp_lib_saturation_arithmetic=202603L`、`__cpp_lib_to_chars=202306L`。版本号仅记录实测，不用于选择分支。 |
| Windows ARM64 | [Arm 官方原生 GCC](https://github.com/arm/gnu-toolchain-for-windows-on-arm64/releases) 为实验性构建。按远端摘要校验原生 ZIP，不拿 x64 模拟或交叉编译代替目标运行。动态运行时未能捕获 `span::at` 异常；mcpp、CMake 与发布包均使用静态运行时。[独立探针](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50456718822/job/155686826383) 和[根工程默认链接参数](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50460356971/job/155698294358) 均通过异常测试。 |

`from_chars` 的现有调用使用 `ec` 和 `ptr`，不依赖 C++26 结果类型的布尔转换。`function_ref`、`inplace_vector`、反射、执行器尚非构建要求。不要把工具链通过本项目的测试解释为实现了全部 C++26。

## 构建与核查

从空目录开始，准备 [README](../README.md) 中的第三方依赖。选用 g++ / libstdc++，Windows 使用 MinGW-w64 目标库而非 MSVC 库。[CMake 4.5+ 与 Ninja](https://cmake.org/cmake/help/latest/manual/cmake-cxxmodules.7.html#import-std-support) 需能发现 `libstdc++.modules.json` 和它指向的标准库源码。独立探针不依赖第三方库。

```sh
g++ -print-file-name=libstdc++.modules.json
cmake -S scripts/module_probe -B build/probe -G Ninja -DCMAKE_CXX_COMPILER=g++
cmake --build build/probe
ctest --test-dir build/probe --output-on-failure --no-tests=error

cmake -S . -B build/cxx26 -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=g++ -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build/cxx26 -j4
ctest --test-dir build/cxx26 --output-on-failure --no-tests=error
```

探针导入版本和饱和转换模块，在 `jthread` 中捕获另一模块单元触发的 `out_of_range`。它不是完整工程或签名服务验收。换目标、编译器或 ABI 时换构建目录；不要混用 BMI、对象文件或标准库。旧版 `-DCMAKE_CXX_STANDARD=23` 会被拒绝，不再提供非模块构建开关。

## 行为约束

- [饱和转换](../qqnt/src/util/saturating_u32.cppm) 仅用于既有的截顶字段。按特性宏区分 C++26 草案名称 `saturate_cast` 与 `saturating_cast`，不再提供手写替代。测试覆盖零、上限两侧和 64 位最大值。[TLV 长度](../qqnt/src/codec/tlv.cpp) 超限依然拒绝。
- [ProtoReader](../qqnt/src/codec/mini_proto.cpp) 先检查输入长度再用 `span::at`，截断和非法第十字节返回失败，不通过异常控制流程。[HTTP 长度解析](../qqnt/src/net/http_response_reader.cppm) 仍要求数值转换成功且到达输入末尾，拒绝 `4abc`。
- `qqnt/src/highway/frame.cpp` 先核对声明长度并完整验证头部，再拷贝正文；空头仍然合法。发送组帧复用不变的元数据，只重写序号、偏移、长度和当前分块摘要。空文件、尾块不足、默认块大小的输出保持一致。此处尚未改为流式上传，也未将摘要工作迁出事件循环。
- 相同 GCC 14.2 C++26 Release 参数（`-O2`）下，以合成 16 MiB 缓冲、64 KiB 切块重复运行四次，组帧结果均为 256 帧、整体散列一致。计量期间 C++ `operator new` 调用从 7,689 降到 6,406（约 16.7%），不含 C 库分配。这个对照不能证明端到端提速或峰值内存下降。

## 候选包与回滚

[发布流程](../.github/workflows/release.yml) 直接调用[日常构建工作流](mcpp.md#构建缓存与候选包)：Linux 两架构和 Windows x64/ARM64 全部用 mcpp，Windows ARM64 的第三方静态依赖暂由同 ABI vcpkg 提供。Linux 和 Windows x64 运行独立模块探针；Windows ARM64 由 Arm GCC 的模块消费者探针和 mcpp 主构建完成模块链路验证，并检查运行时依赖。主程序打包后解压到临时目录，用解压出的可执行文件运行 `--help` 和配置、管理接口、OneBot 消息回环测试。Windows 额外校验 PE 架构，不能依赖编译器目录里的 DLL。分支手动运行只生成候选，不创建 Release；只有版本标签且所有目标构建通过才进入发布任务。

放行前按[清单](modernization.md#6-发布前验收)复核临时配置、重复启动、打包、性能及原生回归。未验证的目标不能视为已支持。回滚使用之前验收且校验通过的整套二进制或镜像；源码回退到对应提交后用其构建文档从空目录重建。不覆盖已有配置和设备标识。
