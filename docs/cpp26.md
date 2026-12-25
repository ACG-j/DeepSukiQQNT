# QQNT C++26 工具链说明

`qqnt/` 自有 C++ 代码统一使用 **C++26 + 命名模块**，通过 [mcpp](mcpp.md) 驱动 LLVM/Clang + `libc++` 构建，不再维护 C++23、GCC 或非模块构建路径。第三方依赖（如 Trantor、OpenSSL、zlib、c-ares、SILK）由 `mcpplibs.mwrap` 独立配置并遵循各自标准。

## 语言特性与标准库选型

**选型顺序：C++26 → C++23 → C++20 → C++17**。优先选用能减少手写逻辑、表达清晰所有权或避免多余拷贝且目标平台已实现的特性；若某项新特性在当前目标不可用，统一退回较早标准库接口，不降编译标准，也不维护双份实现。

项目直接依赖的 C++26 / C++23 特性包括：

- `import std;` 标准库模块与命名模块（`.cppm` / `.cpp`）
- `std::span::at`（带边界检查的视图访问，用于协议读取）
- 饱和整数转换 `std::saturate_cast`（按特性宏兼容草案名 `saturating_cast`，见 [`qqnt/src/util/saturating_u32.cppm`](../qqnt/src/util/saturating_u32.cppm)）
- `std::expected::transform`（错误透传）与 `std::from_chars`（数值解析）

## 四平台统一工具链

| 平台 | 编译器 / 标准库 | 运行时策略 |
| --- | --- | --- |
| Linux x64 / ARM64 | `mcpp` 托管 `llvm@latest`（Clang + `libc++` + `lld` + `libunwind`） | 链接系统 `glibc@system`，静态链接 C++/unwind 与核心依赖 |
| Windows x64 | MSYS2 `CLANG64`（Clang + `libc++` + `lld`） | 静态链接 C++/unwind 与核心依赖，PE 导入检查禁止依赖编译器目录 DLL |
| Windows ARM64 | [`mstorsjo/llvm-mingw`](https://github.com/mstorsjo/llvm-mingw/releases) 原生 UCRT | 静态链接 C++/unwind 与核心依赖，PE 导入检查禁止依赖编译器目录 DLL |

> 历史对照记录见 [`docs/archive/modernization.md`](archive/modernization.md) 与 [`docs/build-baseline.md`](build-baseline.md)。此前测试表明 MSVC STL 缺少 `span::at` 与饱和转换，因此 Windows 不使用 MSVC 静态库，也不混用不同 ABI 的预编译产物。

## 验证探针

独立模块探针 [`scripts/module_probe/`](../scripts/module_probe) 用于验证跨模块异常、线程与 `import std;` 链接。在日常构建与打包时，`mcpp` 与 CI 自动覆盖模块发现、编译单元缓存与链接校验：

```sh
mcpp build --release --strict
python3 scripts/check_mcpp_modules.py
```

切换目标三元组、编译器或标准库 ABI 时，不要复用旧的 BMI 或对象缓存；使用干净构建目录重新编译。

## 关键行为约束

- [`qqnt/src/util/saturating_u32.cppm`](../qqnt/src/util/saturating_u32.cppm)：仅用于既有的截顶字段；TLV 长度超限仍显式拒绝。
- [`qqnt/src/codec/mini_proto.cpp`](../qqnt/src/codec/mini_proto.cpp)：先校验长度再使用 `span::at`，截断或非法变长整数返回错误值，不靠异常控制流程。
- [`qqnt/src/net/http_response_reader.cppm`](../qqnt/src/net/http_response_reader.cppm)：要求 `from_chars` 成功且消耗全部输入，拒绝 `4abc` 类尾随字符。
- [`qqnt/src/highway/frame.cpp`](../qqnt/src/highway/frame.cpp)：先校验声明长度与头部再复制正文，复用不变元数据减少多余分配。

## 候选包与回滚

[`release.yml`](../.github/workflows/release.yml) 复用 [`mcpp.yml`](../.github/workflows/mcpp.yml) 构建四平台产物，只编译一次并在同任务内打包、检查依赖与解包回环测试。手动触发工作流仅产生候选包，不会创建 GitHub Release；回滚时请使用已校验通过的历史 Release 整套二进制或容器镜像，不覆盖现有 `config.json` 与 `keystore.json`。
