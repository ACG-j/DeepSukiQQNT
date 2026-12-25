> **历史归档**：本文记录 `qqnt/` 迁移至 C++26 命名模块、LLVM/Clang + `libc++` 及 `mcpp` 托管依赖前的执行过程与验收记录。当前构建、依赖与发布流程请以 [docs/mcpp.md](../mcpp.md)、[docs/cpp26.md](../cpp26.md) 和 [docs/versioning.md](../versioning.md) 为准。

# QQNT C++ 现代化执行清单

目标是让自有 C++ 业务使用命名模块，日常开发、依赖管理和测试以 mcpp 为主，mcppls 支持跨模块编辑，CMake 构建同一份源码。**模块化首先要降低业务耦合，文件改名不算完成。** 构建基线改为 C++26 命名模块；构建候选包不等于发布新版本。

- 约束见 [AGENTS.md](../../AGENTS.md)。当前构建方法见 [mcpp 开发指南](../mcpp.md)，[版本和发布规则](../versioning.md)区分分支候选和标签发布，生产切换与回滚条件见 [C++26 迁移说明](../cpp26.md)。
- 从最新 `upstream/main` 切短期主题分支，向上游 `main` 提小 PR；不直接写主线。每批只改一个可独立回退的边界。试验可以放在 fork，不维护第二套业务实现。
- 每完成一项就把 `[ ]` 改为 `[x]`，在该行或紧随其后的缩进段落记录**改了什么、如何验证、结果**，可引用 PR、CI 或测试路径。独立任务分行，部分通过只记进展。失败、跳过、未测分别写清；不得附账号、令牌或真实聊天数据。
- 每批迁移检查：原行为测试通过；新增依赖无环且方向正确；公开接口不泄漏实现；新文件和迁移结果均不超过 600 行；两条构建路径使用同一实现。不要把特性优化、行为变更和机械迁移混在一个 PR 中。

## 收尾：边界与依赖

- [ ] 两个 CLI 分别迁移到命名模块，清除基础设施转接头，保留外部接口与测试夹具。
- [x] 按职责拆分 SSO、NTLogin、签名命令清单、C ABI 实现和编解码测试，目标单文件 400 行以内。SSO 传输拆为生命周期、凭证、渠道、请求职责；NTLogin 的 OpenSSL 例程、白名单数据、C ABI JSON/回调桥和 codec 测试分别拆分。mcpp/CMake C++26 构建与 212 项 CTest 通过，变更后的 QQNT C++ 文件均不超过 400 行。

## 会话、运行时与适配器命名模块

- [x] `wtlogin`、签名与 SSO：`qr_attempt`、`qsign_types`、`sso_types` 独立导出，存储不再导入传输实现。`test_trans_emp_split`、`test_sign_split`、`test_msf_split` 覆盖回复解析、取消、超时和序号复用。
- [x] `management.config` 独立导出。`native/qqnt_api.cpp` 直接导入所需模块，公开 `native/qqnt_api.h` 未改。纯 C17 消费者分别链接 mcpp 和 CMake 静态库通过。
- [x] Session（22 个接口，最长 398 行）：`SessionState` 持有二维码流程与存储，`SessionLifecycle` 推进代次，独立处理票据导入、敏感数据清理与文件原子替换。`test_session_split_lifecycle`、`test_session_reconnect` 覆盖回调内取消、再次登录、登出和断线重连。
- [x] Runtime（19 个接口，最长 357 行）：`BotClient` 组装服务并发出停止信号，`ClientEvents` 管监听器，联系人和消息索引由各自服务管理。`outbound_types` 不依赖转发或上传实现。`test_bot_client_cache`、`test_bot_client_lifetime`、`test_forward_nodes` 验证缓存淘汰、销毁后回执和转发回退。
- [x] OneBot（25 个接口，最长 389 行）：配置、九组动作、CQ 段解析、消息转换、订阅及传输分别导入。`test_onebot_actions`、`test_onebot_management`、`test_onebot_reverse_ws` 及进程消息回环通过。
- [x] Milky（3 个接口，最长 320 行）：`protocol_adapter` 只转换协议，`api_router` 调用运行时，`server` 管传输和启停。`test_milky_split` 通过 HTTP、WS 回环和 `HistoryRequest` 生命周期用例；后者直接验证停止、重启和销毁后旧请求失效，不是真实群历史查询。
- 本批 Linux x64：`mcpp build --release --strict --offline`、`test_mcpp_abi.py` 和 `test_mcpp_integration.py`（24 例）通过；同源 CMake Release `ctest -E '^qsign_auth$'` 212 通过、外部签名 1 跳过。`prepare_mcpp.py` 与 CMake 两份编译数据库的 358 个 QQNT C++ 单元一致。未使用真实账号或签名服务。
- [x] 收尾批复核：mcpp x86-64 Release 严格离线构建、纯 C17 ABI 和 13 项 mcpp 测试通过；同源 CMake Release 212/212 通过（外部签名 1 项按环境跳过）。依赖检查 435 个 QQNT C/C++ 文件无违规。
- [x] [Windows x64 首轮失败](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50493957650/job/155802527476)：`keystore_replace.cpp` 先包含 `windows.h`，MinGW 在 C 链接上下文中引入标准库声明，与 `import std` 冲突。将 `<cstdlib>` 放在平台头之前，[Windows x64 第二轮](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50494710410/job/155804862303) 已编译通过该单元，随后在两条 CLI 链接时发现独立问题。
- [x] 复现并修复 MinGW 的 `std::make_shared` 重复符号。第二轮的四个报错单元（`forward_images`、`media_pipeline`、`bot_client`、`session_lifecycle`）原来只导入标准库。用 MinGW 16.2 交叉编译一个导出 `shared_ptr` 工厂的模块和包含 `<memory>` 的消费者，复现 `__tag` 重定义。在实现的全局模块片段包含 `<memory>` 后，`objdump -h` 确认该符号进入 COMDAT，最小示例链接通过。交叉链接不代表 Windows 原生运行。
- [x] 将 8 个模块接口中的完整 JSON 头改为前置声明。[Windows ARM64 原生编译](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50495667777/job/155807802883) 在 `config_file.cpp` 初始化 JSON 时触发 GCC 17 `apply_identity_attributes` 内部错误。完整模板定义留在使用它的翻译单元。138 个 `.cppm` 均不再包含 `json.hpp`，Linux x64 两套构建通过，相关 CTest 32 通过、外部签名 1 跳过，C17 与 24 项进程集成通过。原生结果见 [#59 检查](https://github.com/xiaojiang233/DeepSukiQQNT/pull/59/checks)。
- [x] 隔离会话容器和监听器的头文件。[Windows ARM64 后续原生编译](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50497469711/job/155813205800) 已通过配置初始化，在 `bot_session.cpp` 合并 `session_channel` 与 `std` 的 `unordered_set` 构造函数时发生 `noexcept` 冲突。会话通道统一导入 `std`，Trantor 的 `TcpServer` 和时间轮留在两个监听实现中。Linux x64 mcpp 严格构建、C17 与 24 项集成通过；CMake 212 通过、外部签名 1 跳过。原生结果见 [#59 检查](https://github.com/xiaojiang233/DeepSukiQQNT/pull/59/checks)。
- [x] 缩短 OneBot 的编译依赖链。`action_router` 将历史动作放到实现私有状态，WS/Forward/Reverse 只依赖 `ActionInvoker`，事件订阅只依赖事件发布职责；未增加转发模块。`report_mcpp_build.py` 当前最长接口链为 9 层，mcpp/CMake 构建及 OneBot 回环测试通过。

## 开发环境与 mcpp 主构建切换

- [x] 删除独立 Windows 预热工作流。Release 调用日常原生 CI，四个目标统一从 mcpp 报告打包。[合入 SILK 前的候选构建](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50588702339) 四目标通过，发布步骤跳过。
- [x] 将 #66 的 SILK 依赖接入共用构建流程。[四个原生目标](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/51078638766) 均通过 mcpp 构建和 CLI 集成测试。
- [x] Windows ARM64 C ABI 独立检查。构建报告和工具链契约均校验原生 GNU 目标，识别 `aarch64-windows-gnu` 和 `aarch64-w64-mingw32`。CLI 测试不再覆盖失败退出码。[原生 PR 检查](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/51078638766/job/157717609876) 和候选包任务都实际编译、链接并运行了 C17 消费者，均打印 `PASS`。
- [x] Windows ARM64 主构建迁移到 mcpp。`4e0f267` 在原生 Arm MinGW GCC 上构建两个 CLI、检查 PE 导入并运行四组集成（22 通过、2 跳过）。[候选包](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/51078553315/job/157717602972) 从同次 mcpp 报告取主程序，解压后配置、管理和消息回环 13 通过、2 跳过。缓存复用另列。
- [ ] 核对 Release 对 `main` 开发 CI 的 mcpp、Trantor 和 ARM64 依赖缓存恢复；只复用依赖，不复用其他引用的可执行文件。mcpp 业务 unit cache 已改为按提交滚动保存，待主分支实跑验证。
- [x] [PR #57](https://github.com/xiaojiang233/DeepSukiQQNT/pull/57) `37b5638` [三平台 mcpp](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50487993911) 和 Windows ARM64 原生检查通过。Linux x64、Windows x64 均命中 mcpp 缓存，主构建分别为 2m46s、4m14s；仅 Linux x64 编译 Catch2，206 通过、1 项外部签名跳过。

- [x] 真实 Neovim 工作区：`python3 scripts/prepare_mcpp.py --trantor` 补齐开发依赖。离线模型来源 `mcpp`，264 个自有 C++ 单元与 CMake 一致（53 个模块接口/分区）。`qqnt.cppm` 诊断 0，`std` BMI 构建成功，从 `rich_media_requests.cpp` 定义跳转到 `saturating_u32.cppm:10`。
- [x] 复核 `mcpplibs` 索引 `b10888eb`：JSON/Catch2 继续用 mcpp 管理；未收录 Trantor，OpenSSL、zlib 和 c-ares 保持与 Trantor 同源，避免混用 OpenSSL 3/4。两个 CLI 的隔离进度见第 1 节。
- [x] `scripts/test_mcpp_abi.py` 从同次 mcpp 构建的工具链契约编译纯 C17 消费者，在 Linux x64 实际链接静态库并运行通过，接入 Linux 两架构 CI。
- [x] [Linux x64](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50486155877/job/155778537463) 和 [Windows x64](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50486155877/job/155778537047) 原生 mcpp 通过。Windows 用同一套 UCRT64 GCC 构建 Trantor 和主程序，`dialect_cxxflags` 使 `std` BMI 也使用基线 ISA；两个 CLI 的 PE 导入检查通过，22 例通过、2 项 POSIX 跳过。
- [x] [Linux ARM64 原生 mcpp](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50487993911/job/155784192955) 使用系统 GCC、glibc 和分发版的静态 C++ 运行时，解决宿主内核头与 [libstdc++ 不一致](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50487350576/job/155782180689)。主构建 2m03s，C17 消费者和 24 例回环通过。
- [x] Linux x64 Docker 由 mcpp 编译 QQNT，使用系统 glibc、静态 C++ 运行时，移除构建 RPATH。`docker build -f deploy/qqnt/Dockerfile` 成功，最终镜像断网执行 `--help`、临时配置初始化及检查通过；未部署或登录。
- [ ] Linux ARM64 Docker 构建和运行。
- [x] 普通 PR 取消 Linux 和 Windows x64 上的重复 CMake 构建，mcpp 使用 `-j auto`。[Linux x64](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50484860459/job/155774574012) 主构建 2m32s、Catch2 编译 117.93s，实际用例执行 23.13s。
- [x] [Windows x64 第二次构建](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50486818770/job/155780551997) 命中 mcpp 主缓存键，主构建 3m12s，两个 CLI 导入检查与回环通过。
- [x] [Linux x64](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50487350576/job/155782180630) 经前缀键恢复缓存后显式刷新包索引，主构建 2m18s，C17、回环和 Catch2 通过（外部签名跳过）。
- [x] 解除 Windows ARM64 PR 构建的双线程限制，[#65 原生构建和回环 5m11s，5/5 通过](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50585235557/job/156086937680)。对比 [#64 冷构建](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50582925399/job/156079843706)：依赖 8m57s（恢复 0 包），构建和回环约 8m30s。
- [ ] 为三平台 mcpp 在主分支准备可复用缓存；Windows x64 单独缓存静态 Trantor，核对工具链变更失效与后续 PR 复用。
- [x] Windows ARM64 的 vcpkg 按工具链和实际 ABI 计划分键。[日常 PR](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50588149193/job/156095909883) 和[手动候选包](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50587970566/job/156095361095) 均从 `main` 恢复 7 个包，CTest 各 5/5 通过。Windows x64 不再使用 vcpkg。
- [x] [Windows ARM64](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50487993883/job/155784231483) 缺官方原生 mcpp 宿主，保留原生 MinGW GCC 和 CMake。普通 PR 模块探针通过，纯 C 接口与四组 CLI 集成 5/5 通过（CTest 11.83s），手动保留完整测试。
- [x] `scripts/report_mcpp_build.py` 复用同次构建报告、GCC 扫描结果与 Ninja 日志，无需再构建。Linux x64 实测 53 个接口/分区，最长导入链 3 层，`platform.profile` 有 72 个直接导入者。

## 协议模块与原生回归

- [x] Windows ARM64 原生检查扩展到完整离线 CTest。[首轮](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50475123447/job/155744699089) 发现 203 个 Catch2 用例和 3 个集成入口，205 通过、外部签名 1 跳过。Catch2 只在测试时启用，默认发布清单不安装。
- [x] 修复 Linux ARM64 心跳重连回归中的 Catch2 并发断言崩溃，并检查 OneBot 回环夹具同类问题；不能删掉对帧的校验。[原生失败](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50475123447/job/155744699385) 为 Catch2 在两线程重入输出重定向；会话夹具把首个异常交给停止屏障后的测试线程，OneBot 夹具回传静态错误标签。Linux x64 心跳重连 60 次、模拟坏帧回传 15 次通过；[原生 Linux ARM64 复验通过](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50476423833/job/155748791036)。
- [x] [四平台打包任务](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50477820473) 现在解包后直接运行 CLI、临时配置、管理接口和 OneBot 消息回环。Linux 两个目标各 15 例通过，Windows 各 13 例通过、2 项 POSIX 信号测试跳过。Linux x64 去掉归档内可执行位的负例能阻止验收。
- [x] 修复 [Windows x64 链接失败](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50476423833/job/155748790825)：消息分区内联函数的静态十六进制表被多个实现单元定义。改用局部常量视图，[Windows x64](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50477537281/job/155752220244) 和 [Windows ARM64](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50477537281/job/155752220614) 均重新链接并通过回归。
- [x] 领域值拆为 `contact_types`、`message_types`、`push_events`，替代 448 行的 `entities.hpp`。联系人、文件、消息协议及共享 OIDB 回复均改为模块，群操作与社交运行时头不再导入联系人编解码。协议目录不再有项目头文件。CMake 依赖扫描：46 个主模块、7 个内部分区、60 个实现单元，88 条边无环；395 个文件无分层违规。两套编译数据库的 264 个 QQNT 单元一致，只有 `-std=c++26`。
- [x] 群提醒额度独立于群文件，长消息复用 `proto_fields::visitFields`。`test_long_msg.cpp` 在旧实现上 3 例 13 项断言通过，固定群聊和私聊请求、重复资源 ID、缺失字段、损坏压缩包和 16 MiB 解压边界。迁移后 `test_group_fs_split.cpp`、`test_message_bytes.cpp` 和长消息回归通过。
- [x] 新增 `test_onebot_message_integration.py`，启动真实 `qqnt_onebot`，回环模拟签名、注册、心跳和 MSF 回执。核对群号、中文与 CQ 转义、等待回执、跨端点按 ID 读回；POSIX 另验挂起发送时注销退出。Linux x64 两条用例连续 60 轮通过。CMake 与 mcpp 均执行，不代替真实账号验收。
- [x] [纯 C 消费者](../../qqnt/tests/native_consumer.c) 只包含公开 C 接口及标准头，验证错误、回调、监听启停与销毁。Linux x64 `gcc -std=c17` 生成的同一对象分别链接 CMake 和 mcpp 的 C++26 静态库，各 25 次通过。Milky 模拟对端也改在测试线程断言，`qqnt_c_consumer` 和 Milky 联合场景各 30 次通过，CMake Release 全套 212 通过、外部签名 1 跳过。
- [x] 关闭管理接口测试收到的 401 响应。Python 3.14 `PYTHONWARNINGS=always::ResourceWarning` 复跑 mcpp 的 4 组进程集成共 24 例通过，无资源告警。
- [x] 在合并链接修复与纯 C 回归的 `53c8f10` 上复测。Linux x64 CMake Release、ASan + UBSan、TSan 三个独立构建各 212 通过、1 外部签名跳过。严格离线 mcpp Release 下 Catch2 206 通过、1 跳过，10,432 项断言通过，Python 24 例通过，增量探针 11 → 21 → 22。`mcppls check` 对联系人、群提醒、消息编解码、TLV、异步 HTTP、库外消费者 6 个单元均返回 0。分层检查 396 个文件无违规。mcpp 与 CMake 的 264 个 C++ 单元完全一致。
- [x] [`03624cd` 的原生 CTest](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50477862083)：Linux、Windows 各 x64 与 ARM64 都是 211 通过、1 外部签名跳过。每个平台均运行纯 C 消费者和 4 组进程集成。CI 不运行独立服务的 `qsign_auth`，因此比本机少一项。

## 业务模块与版本管理推进

- [x] 编译标准保持 C++26，特性选型按 26 → 23 → 20 → 17，记录实际可用性与行为收益；Windows ARM64 接受实验版原生 GNU 工具链，保留原生测试门槛。见 [选型规则](../cpp26.md) 和下方原生探针记录。
- [x] 迁移 Highway 帧、上传、MSF 连接；保持字节、上传顺序、取消和事件循环所有权。`test_highway.cpp`、`test_http_transport.cpp`、`test_backup_dns.cpp` 验证固定帧、回环超时、逐帧确认和地址过滤。连接实现 441 → 347 行。
- [x] 从系统服务提取 OIDB 帧，从群管理提取 Highway 会话、置顶归入社交，复用字段遍历；先用固定字节和错误语义用例核对旧实现。`test_service_boundaries.cpp` 在旧实现与模块下均通过；群操作实现 542 → 291 行。
- [x] 迁移系统服务、群操作、社交操作、富媒体、空间等独立协议接口，验证直接导入和既有行为。`test_modules.cpp` 在库外直接导入；Linux x86-64 CMake Release 迁移前后 CTest 分别 204、206 通过，各跳过外部签名 1 项（新增 2 个地址策略用例）。CMake 扫描 35 个模块、37 个实现单元、44 条跨模块边，无环。387 个文件无依赖违规，78 个变更文件体量检查通过。
  - mcpp 严格离线 Release：Catch2 202 通过、外部签名 1 跳过，Python 22 通过；模块增量探针 11 → 21 → 22。两套编译数据库 244 个 QQNT 单元一致，全为 `-std=c++26`。
- [x] 修复 [Windows x64 DNS 测试编译失败](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50466109852/job/155716515968)：WinSock 间接在 C 链接区首次加载 libstdc++ 声明，与 MSF 模块冲突。改在 WinSock 前包含 `<cstdint>`，[Windows 原生复测通过](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50466665869/job/155718230836)。
- [ ] 跟踪 mcppls 的 clangd `ExtractFunction` 自检。`highway_session.cpp`、`upload_budget.cpp`、`tlv.cpp`、`async_http.cpp`、`test_modules.cpp` 通过。`oidb.cpp` 和 `msf_client.cpp` 对 `break/continue` 的提取检查退出 3，独立 11 行无模块 `switch` 样例亦可复现；两个文件的 `mcppls serve` 实测定义跳转、悬停、注入诊断和撤销清除通过。保留命令行检查缺口，不关闭重构能力。
- [x] 处理 Windows ARM64 新实验版 GCC 17 的 [JSON / 标准库模块声明冲突](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50466388884/job/155717394151)。[原生最小复现](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50467499007/job/155720841851) 中先包含 `<algorithm>` 后导入模块触发 `noexcept` 冲突；[先包含 `<functional>`](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50467360662/job/155720421731) 通过。但[仍在不依赖 JSON 的网络模块复现](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50467810165/job/155721804989)，移除头顺序绕行，改用原生声明合并探针选择工具链。[原生探针](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50469134448/job/155725919458) 拒绝 2026.12.19 快照，2026.12.15 包（GCC 17 实验版）通过。[原生整包](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50469173720/job/155726111112) 构建、模块探针、CLI 和打包通过，配置 3 通过、1 跳过；不代表完整 Catch2 验收。
- [x] 定义框架版本权威来源、兼容边界、0.x 升级规则、预发布与稳定发布、构建追溯和回滚。版本工具统一检查、预览和更新 C++ 与 mcpp，正常开发不修改版本。[版本工具](../../scripts/qqnt_version.py) 的 15 项回归通过。隔离副本实测 `0.3.0` → `0.4.0-rc.1`、模拟匹配标签和 `mcpp build --configure-only --strict --offline` 通过，仓库仍为 `0.3.0`。
- [x] 移除顶层 vcpkg 清单遗留的 `0.1.1`，让它只描述依赖，不再成为第三份框架版本。下方四平台候选构建均成功解析清单并完成打包。
- [x] 分离候选、预发布、正式版与旧线补丁。发布步骤只接受新建标签，不使用 `--clobber` 或 `release edit`；本机用模拟 `gh` 执行工作流片段，验证 RC、Latest、旧线补丁、拒绝覆盖及校验文件；未创建标签或发布。
- [x] [业务模块 #49](https://github.com/xiaojiang233/DeepSukiQQNT/pull/49) 和 [版本管理 #50](https://github.com/xiaojiang233/DeepSukiQQNT/pull/50) 分别 7、5 项检查通过。[`d959549` 的四目标候选包](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50469173720) 构建通过，发布步骤跳过。下载后复核 4 份记录的源提交、编译器、Trantor、vcpkg 与包版本，5 个归档的 SHA-256 均相符。两种架构的 PE / ELF 与依赖检查通过，Windows 一键包的 CRC 和主程序一致性通过，Linux x64 解包后配置集成测试 4 项通过。
- [ ] 下一次经授权的真实发布另核对标签保护、Release 标记和资产，不用模拟结果代替。

## 工具链决策更新（取代下文旧的双标准计划）

- [x] [Windows 原生探针](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50455358820/job/155682584163)：MSVC 19.52.37032 能用 `import std;`，STL 202609 无 `span::at` 和饱和转换。Linux 本机和 MinGW x64 的 GCC 16.2 分别报告 `202311L` / `202603L`，详见[工具链核查](../cpp26.md)。
- [x] mcpp、CMake 和测试统一 C++26 命名模块。移除 89 处条件分支，22 个接口、22 个实现单元、13 条跨模块依赖无环。Linux x86-64 两套编译数据库的 225 个 QQNT 翻译单元均只用 `-std=c++26`，CTest 202 通过，mcpp 严格离线 Release 下 Catch2 198 通过，两者各跳过外部服务 1 项；Python 集成 22 通过。模块探针新增跨单元异常与线程检查，mcpp 增量结果 11 → 21 → 22。
- [x] Linux 和 Windows 的 x86-64、ARM64 统一使用 g++。[`9edcb1d` 四目标原生候选构建](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50459960285) 的模块探针、CLI、临时配置、打包及依赖检查通过，分支未发布。Linux 双架构和 Windows x64 的[完整工程 CTest](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50459961343) 各 201 通过、1 外部签名跳过。Windows ARM64 使用实验性工具链，尚未运行完整 Catch2 套件。
- [x] 修复 Windows ARM64 的 GCC 在配置初始化时报告的 `apply_identity_attributes` 编译器内部错误，保留配置和日志快照行为。[隔离复现](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50457937889/job/155690636742) 中原实现和只调头文件顺序均失败，前置声明 JSON 后通过。事件队列改为拥有字段，快照时序列化；新增字段所有权用例在改动前后均通过。[原生复测](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50458310881/job/155691812785) 中两个原失败单元均已编译通过，构建在另一个单元失败。
- [x] 解决 Windows ARM64 GCC 17 在 `session_qr_login.cpp` 中合并 `std::unordered_set` 构造函数的 `noexcept` 声明冲突，不改会话逻辑。[最小对照](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50459668920/job/155696103639) 中调换导入顺序能解决 GCC 17 的冲突，但会破坏本机 GCC 16。将 TLV 接口限制为所需的标准头，`import std;` 留在实现单元。[ARM64 原生整包](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50459960285/job/155697064929) 通过。
- [x] 修复 Windows 上资源回调销毁测试与后台读文件句柄之间的清理竞争，保留退出时的立即断言。[原生失败](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50457656592/job/155689739270) 后改为借用只读夹具，不在测试结束时删除后台可能仍持有的文件。Linux 重复 50 次通过；[Windows x64 原生复测](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50458732498/job/155693148802) 201 通过，1 项跳过。
- [x] 修复 GNU 模块默认开发档与 `-O0` 消毒器构建中 `std::memory_order` 运算符重复定义。4 个受影响的翻译单元在导入模块前引入 `<atomic>`。Linux x86-64 下 mcpp 严格离线 dev 构建成功，Catch2 198 通过，1 项跳过；Python 集成 22 通过。一次复测在管理监听就绪前进程退出，原样重跑通过，单独重复该用例 50 次均通过，原因未定位。
- [x] 普通 CMake 开发构建在 Windows ARM64 也静态链接 GNU 运行时。[原生对照](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50460356971/job/155698294358) 用根目录 CMake 添加独立探针、去掉探针显式链接参数，识别 `ARM64`，Ninja 生成 `LINK_FLAGS = -static`，线程和跨模块异常测试通过。
- [x] Docker 改用同一套 C++26 模块源码。Linux x86-64 上 Ubuntu 26.04、GCC 16.0.1、CMake 4.5.1、Ninja 从 `76abe7e` 构建镜像 `2b9a1a9cba09`，`ldd` 无缺失依赖；断网容器 `--help`、临时配置生成和连续两次检查均通过，检查前后文件逐字节一致。未做 ARM64 镜像及部署验收。

## 0. 建立基线

- [x] 核对起点。2026-12-18 上游与 fork 的 `main` 均为 `3e401d8`；此提交的 `mcpp.toml` 仍选 C++23，CMake 按能力选 26 或 23，Release 和 Docker 默认 23。
- [x] 盘点大文件。`3e401d8` 下 `qqnt/` 有 20 个自有 C++ 文件超过 600 行（源码 13、工具 2、测试 5），逐项列在第 4 节。复查命令见文末。
- [x] 确认两处目录间双向依赖。`protocol/system_services.hpp` 为 `DeviceIdentity` 引入 `session/session_store.hpp`，而 `session/bot_session.cpp` 引入协议服务；`runtime/media_pipeline.cpp` 调用 `onebot11::parseMessageJson`，而 `onebot11/server.cpp` 依赖媒体管线。这里只确认现状，修复见第 2 节。
- [x] 完整工程基线（`1c4eb39`）：mcpp 下 Catch2 108 通过、1 跳过；CMake/CTest 112 通过、1 跳过。环境和四项差异见[基线记录](../build-baseline.md)。
- [x] [测量三种构建](../build-baseline.md)：同一提交下 mcpp 和 CMake 编译项目翻译单元数均为 49（干净）、1（改实现）、10（改公开接口）。记录了并行度、缓存、耗时、RSS 估算与产物大小。
- [x] 加入 [PR 文件体量检查](../../.github/workflows/qqnt-size.yml)。`python3 scripts/test_qqnt_size.py` 的 4 组临时 Git 仓库测试通过，覆盖新增、改名、增行、缩减和基线分叉。提交后可用 `python3 scripts/check_qqnt_size.py upstream/main HEAD` 复查。新路径按新增处理，职责是否真正拆开由评审检查。

## 1. 打通构建和编辑器

- [x] mcpp 开发构建启用 C++26 和 `.cppm` / `.cpp` 发现。Linux x86-64 干净 Release 构建与测试数据库分别有 50 / 63 条命令，均只有 `-std=c++26`。`python3 scripts/check_mcpp_modules.py` 实测首次、改实现、改接口输出 11 → 21 → 22。Catch2 108 通过、1 外部服务跳过；另跑三组 Python 集成共 18 个用例通过。
- [x] 正式 `DeepSuki::QQNT` 增加[可选同源模块构建](../mcpp.md#验证命名模块)。Linux x86-64 的 CMake 4.5.1 / Ninja / GCC 16.2.1 下，`test_modules.cpp` 扫描结果同时需要 `deepsuki.qqnt` 和 `std`，修改接口会重编该消费者。C++26 模块与默认非模块 C++23 各 CTest 120 通过、1 外部服务跳过；mcpp C++26 Catch2 116 通过、1 跳过，Python 19 通过，增量探针 11 → 21 → 22。Docker 和发布保持非模块，未做跨平台模块验收。
- [x] [跨模块编辑验证](../mcpp.md)：`4fba1ff` 的 `deepsuki.qqnt` 在独立的 mcpp 和 CMake 探针中分别识别为 tier 1 / 2。Linux 上以 mcppls 0.0.16 stdio 请求确认定义、悬停声明、补全及改错后诊断出现和撤销后清除。两工作区模块缓存独立，MinGW 与本机产物按目标隔离。未验收图形编辑器插件。
- [x] [mcpp PR 检查](../../.github/workflows/mcpp.yml) 覆盖清单、构建脚本和模块变更。[Linux x86-64 干净环境实测](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50319476515)：Release 构建成功，probe / config / management 分别 7 / 2 / 9 通过，Catch2 108 通过、1 外部服务跳过，模块探针 11 → 21 → 22。
- [x] 逐个核对 OpenSSL、Trantor、c-ares、zlib、nlohmann/json、Catch2 的来源与目标 ABI。优先由 mcpp 管理，无法替代的依赖保留显式供应路径；在干净环境验证并更新开发指南。
  - [六库评估](../mcpp.md#mcpp-原生依赖评估)：mcpp 默认清单接管 JSON 及测试专用 Catch2，其余四库保留显式供应。Linux x86-64/glibc 在 `6dde28f` 副本从空 `target/` 离线构建，Catch2 123 通过、1 外部服务跳过，Python 19 通过，模块探针 11 → 21 → 22。[干净 Debian CI](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50338853369) 未预装系统 JSON 和 Catch2，在线解析并编译 3.12.0 / 3.15.2，结果相同。此项验收限 Linux x86-64/glibc，不含额外的 bubblewrap 隔离。
- [x] 验收真实业务模块的 mcppls 诊断和跳转。移除条件模块声明后，Linux x86-64 下 mcppls 0.0.16 的 `check --root .` 对 `tlv.cpp`、`async_http.cpp` 通过；用 `requires` 验证两个异步入口的调用和返回类型后，`test_modules.cpp` 不再触发 clangd 的 `ExpandDeducedType` 失败，检查也通过。stdio 实测从 TLV 跳到 `wire.cppm` 的 `Reader`，悬停、补全、错误诊断及撤销清除通过。未验收图形编辑器。
- [ ] 隔离 mcpp 的两个 CLI 辅助实现。实测 `--strict` 拒绝 `[targets.*].sources` 和 `[targets.*.build].sources`；当前使用包级源文件。Linux Release 加 `--gc-sections` 后 `nm -C` 确认两个 CLI 不再含对方的 `cli::` 符号。工作区分包小样可隔离输入，但会改变根包 `mcpp build` 与数据库发现；尚未迁移真实工程。
- [x] Windows 控制台：MinGW x86-64 在 `39ad1d0` 的 C++26 模块路径缺少 `_fileno`、`stdout` 和 `stderr`，将 `<cstdio>` 放到 Windows 边界。交叉复查 19 个模块接口、10 个实现单元通过；C++23 同一批实现通过，日志消费者两种模式均链接为 x86-64 PE。未覆盖依赖 Trantor 的 3 个模块接口，不是完整 Windows 构建或原生运行。Linux x86-64 mcpp 197 通过、Python 22 通过、CMake 两条路径各 CTest 201 通过，各跳过外部签名 1 项。
- [ ] 在其他目标复核 mcpp 依赖的 ABI 和头文件来源，分别记录交叉编译和原生测试，特别检查 Windows 静态依赖与 CRT。
- [x] `version.hpp` 的 `kFrameworkVersion` 是版本来源，`mcpp.toml` 仅保留受检副本。PR 和发布入口共用 `check_version()`。`python3 scripts/test_release_version.py` 5 项通过；本地模拟 `v0.3.0` 通过，`v0.2.76` 和清单不符均在构建前拒绝，未发布。

## 2. 先切断跨层依赖

- [x] `DeviceIdentity` 和随机生成移到独立头文件与实现；协议层不再包含会话存储。`test_device_identity.cpp` 对照 `ce99647` 的两组固定请求字节并检查清理会话，`test_config_integration.py` 验证设备配置往返。Linux x86-64 上 mcpp C++26 的 Catch2 111 通过、另跑 Python 19 通过，CMake C++23 的 CTest 115 通过；各跳过 1 项外部服务测试。
- [x] OneBot 在 `forward_nodes.cpp` 解析转发节点，运行时只接收 `ForwardNode`、处理缓存与上传，不再引用 `onebot11`。`test_forward_nodes.cpp` 覆盖嵌套节点和图片、引用与回退、已有转发卡片及非法输入；另跑原图片准备和模拟 HTTP 发送回归。未验证外部服务的嵌套发送。
- [x] [PR 依赖检查](../../.github/workflows/qqnt-dependencies.yml) 扫描接口和实现中的字面 `#include`、`import`、`export import`，分别报告文件环、目录环和反向依赖，不展开宏或求值条件分支。`python3 scripts/test_qqnt_dependencies.py` 9 项通过（含分区、实现单元和经重导出反向依赖）。`python3 scripts/check_qqnt_dependencies.py --root <源码目录>` 在 `ce99647` 检出两条反向引用和两个目录环，在 `c10a4b5` 扫描 130 个文件无违规。

## 3. 分批迁移命名模块

先从叶子模块开始。小模块可只用 `.cppm`，较大模块用接口加实现单元。每次同时迁移直接消费者，删除被替代的业务头；大文件优先按第 4 节拆分，再迁移各职责。仓库外的三模块样例不是工程验收。

- [x] `codec.wire`：`wire.cppm` 声明、`wire.cpp` 实现，旧 `wire.hpp` 仅作[过渡入口](../mcpp.md#验证命名模块)。原声明和函数体未改，mcpp 和 CMake 模块扫描均识别 17 个消费者及实现单元。新增 `test_wire.cpp` 后迁移前后 `[wire]` 5 例、104 断言通过（固定大端字节、含/不含前缀、截断后非零游标与输出不变）。Linux x86-64 mcpp C++26 Catch2 119 通过、Python 19 通过，CMake C++26 模块及 C++23 非模块完整复跑均 CTest 123 通过，各跳过 1 项外部服务。首次 CTest 的 DNS 端口冲突见第 4 节。
- [x] `codec.mini_proto`：`mini_proto.cppm` 和实现单元共用原声明和函数体，`<version>` 保留 `span::at` 能力检测。`test_mini_proto.cpp` 与 `test_codec.cpp` 覆盖固定字节、空字段、溢出、截断、正常 EOF 和失败后不能继续读。mcpp 与 CMake 扫描均为 25 个消费者和 1 个实现单元。
- [x] `codec.tlv`：初次迁移时 `tlv.cppm` 只导入 `std`（当前边界见顶部工具链更新），实现单元另导入 `wire`；会话存储头不再引入登录回复定义。两套扫描均为 13 个消费者和 1 个实现单元。`test_tlv.cpp` 验证重复值在原缓冲区内的地址、尾随字节、1024 项和 1 MiB 边界。
  - 以上两个模块相对 `ab333e7` 的声明和实现命名空间主体逐字未变。Linux x86-64 迁移前后 `[proto],[tlv]` 均 7 例、141 断言通过。mcpp C++26 Catch2 123 通过、Python 19 通过；CMake C++26 模块和 C++23 非模块各 CTest 127 通过，各跳过 1 项外部服务。
- [x] 基础类型、数值、平台、日志与工具：[6 个独立模块](../mcpp.md#验证命名模块)，根模块不重导出。`EventLog` 拥有队列，控制台只借用；二维码四个实现单元共享未导出的内部声明。`test_modules.cpp` 在库外逐个导入。
  - 原实现配 `a4db3bf` 测试与迁移后两套 CMake 均通过基础行为 12 例、380 断言。C++23 合成差分（二维码输入长度 0–600、2048 组消息与联系人数据）19,078,519 字节一致。Linux x86-64 mcpp C++26 Catch2 194 通过、Python 22 通过、模块探针 11 → 21 → 22；CMake C++26 模块及 C++23 非模块各 CTest 198 通过，均跳过外部签名 1 项。197 项注册一致（2 隐藏仅列出），359 个文件无依赖违规。
- [x] `crypto.hash`、`crypto.tea`、`crypto.secp192k1` 与 `codec.sso`、`codec.service_frame` 独立导入，OpenSSL、zlib 留在实现边界。相对 `e643b39` 五组命名空间内声明和实现逐字一致，未改算法、帧格式和错误返回。
  - 迁移前后 `[codec],[crypto]` 均 28 例、1249 断言通过，覆盖现有参考向量、P12/P13、SSO 字段与压缩边界。Linux x86-64 mcpp C++26 Catch2 194 通过、Python 22 通过、模块探针 11 → 21 → 22；CMake C++26 模块和 C++23 非模块各 CTest 198 通过，均跳过外部签名 1 项。197 项注册一致（2 隐藏仅列出），364 个文件无依赖违规。
- [x] 迁移 [7 个网络模块](../mcpp.md#验证命名模块)。`http_ws_util.cpp`（460 行）拆为 `http`、`http_server`、`websocket`，原 15 个函数逐字保留。`http_response_reader`、`async_http`、`backup_dns`、`resource_loader` 实现主体未改。调用方拥有事件循环，请求完成后撤销计时器并释放回调。网络层最长 230 行。
  - `21e00d0` 在旧实现补端点、请求消费和帧长边界。迁移前后网络 17 例、1505 断言，含回环 DNS、断连、超时、事件循环退出；C++26 模块连续 10 轮通过。另以本机回环同时发出即时和静默请求，原 C++23 与新 C++26 均在 15 秒超时后确认各回调仅一次。
  - Linux x86-64 mcpp C++26 Catch2 197 通过、Python 22 通过、模块探针 11 → 21 → 22；CMake C++26 模块、C++23 非模块、C++23 ASan/UBSan 各 CTest 201 通过，均跳过外部签名 1 项。200 项注册一致（2 隐藏仅列出），378 个文件无依赖违规。真实工程的编辑器缺口见第 1 节。
- [x] 迁移传输、上传、签名客户端与登录模块。见[业务模块验收](#会话运行时与适配器命名模块)；同轮回环覆盖 Highway 静默上传上限、分块应答推进及签名队列满载。
- [x] 迁移领域模型与协议服务，验证消息、联系人、群组和媒体的既有输入输出。见[协议模块与原生回归](#协议模块与原生回归)及下方固定字节用例。
- [ ] 迁移会话与运行时，验证重连、队列满载、取消和销毁；明确每份可变状态的唯一拥有者。
  - 模块与生命周期回归已通过（见上）；已有满载用例验证签名和上传预算，不等同于会话与运行时排队压力验证。
- [ ] 迁移 OneBot、Milky、管理接口与 CLI；保留 `native/qqnt_api.h`，用 C 消费者验证公开 ABI。
  - 适配器、管理配置和纯 C 验收已完成。两个 CLI 改为直接导入本批业务模块，CLI 自身的实现与工具头尚未整体迁移。
- [ ] 清点剩余自有业务头与跨模块文本包含，验证工具和测试按需导入，不用全量重导出掩盖依赖。
  - `03624cd` 盘点：130 个 `.hpp`（公开目录 43、实现目录 56、工具 19、测试 12）及独立 C 头 `native/qqnt_api.h`。53 个模块接口或分区和 60 个实现单元仅文本包含两种项目头：`net/event_loop_fwd.hpp` 9 处、`version.hpp` 1 处。根模块不重导出，联系人及消息模块只重导出各自签名需要的 3 个值类型模块。
  - `03624cd` 仍有 22 个只转接 include / import 的过渡头。排除库外导入探针 `test_modules.cpp`，实现、工具和测试的 `.cpp` 中分别有 39、19、67 处直接包含过渡头。下一批先按使用方改为直接导入，再移除无消费者的入口。
  - 本批移除 75 个 `.hpp`，剩余 55 个（公开目录 21、实现目录 3、工具 19、测试 12）。库内 138 个接口/分区、136 个实现单元，按源文件合并同模块的直接导入后共 554 条项目模块依赖，拓扑排序无环，分层检查 415 个文件无违规。库实现除 C ABI 外全部为命名模块，项目头仅保留 `event_loop_fwd.hpp`、`version.hpp` 和 C 头。工具和测试 `.cpp` 对基础层过渡头仍有 10 和 27 处直接包含。

## 4. 逐个拆分超限文件

以下路径相对 `qqnt/`，括号内是 `3e401d8` 的物理行数。可与第 2、3 节交错推进。**每行单独验收**：原文件和拆出的文件均 ≤600 行，记录新职责、最大行数和行为测试结果。测试文件拆分后还要核对两套构建的用例发现情况。

### 业务、传输与工具

- [x] `src/onebot11/server.cpp` 从 2918 行降到 81 行，只做组装和启停。正向监听、反向连接、WebSocket 动作、Webhook、事件订阅、路由与 9 个动作域分责；本批最大 `forward_server.cpp` 358 行。`echo` 留在 WebSocket 边界，群历史由弱引用和代次取消。
  - `4e18a31` 用原实现跑新增 `[onebot]` 11 例、240 条断言，拆后同样通过，覆盖离线动作、缓存、错误、HTTP 流水线、正向 WS 分片与角色。Linux x86-64 三套构建的 137 项 Catch2 注册名称和标签一致（2 项隐藏仅列出）。mcpp C++26 134 通过、Python 19 通过；CMake C++26 模块和 C++23 非模块各 CTest 138 通过，另各复跑 17 个相关用例 5 轮。各跳过 1 项外部服务。
- [x] `src/runtime/bot_client.cpp` 从 2201 行降到 344 行，仅组装、转发和发出停止信号。联系人分页、消息发送、历史与撤回、群管理、社交、媒体和事件分责；每个客户端只建一份联系人缓存、消息索引和发送序号。本批生产代码最大 344 行，测试最大 394 行。
  - `5b9ce9c` 原实现与拆后均通过 `BotClient*` 20 例，其中 `[bot_client]` 15 例、423 断言。回环覆盖跨页 UID、群聊与私聊发包、监听中释放及发包后回包前销毁。Linux x86-64 mcpp C++26 和两种 CMake 的 13 个运行时源文件、154 项 Catch2 注册名称和标签一致（2 项隐藏仅列出）；mcpp 151 通过、Python 19 通过，CMake C++26 模块及 C++23 非模块各 CTest 155 通过，均另跳过 1 项外部服务。C++23 ASan + UBSan 相关 38 例通过，回包前销毁另连跑 30 轮通过。
- [x] `src/protocol/message_codec.cpp` 1797 → 258 行，保留消息组装和图片合并；分段、旧媒体、CommonElem、发送、推送、群通知、历史和操作分离，最大 291 行。`[message_split]` 拆前后 6 例通过，对照固定字节、嵌套回复、ACK 和错误。
  - 本批 4 项协议测试以 `f503ef8` 的用例在原实现上验证。Linux x86-64 拆后 mcpp C++26 和 CMake C++26 模块、C++23 非模块均编译 101 个生产及工具 `.cpp`，182 项 Catch2 注册名称和标签一致（2 隐藏仅列出）。mcpp 179 通过、Python 19 通过，两套 CTest 各 183 通过；均跳过外部签名 1 项。依赖检查 268 文件无违规。
- [x] `src/session/bot_session.cpp` 1652 → 218 行，保留组装和公开 API。`SessionState` 独占状态机写入口，`SessionLifecycle` 推进代次并协调关停，连接、QR、注册、心跳、通道和请求各管自己的操作，最大 397 行。`[session_split]` 拆前后 2 例通过，覆盖回调内取消再登录、先清身份再通知登出。
  - 以 `48bfd0c` 生产代码配最终测试重建：Linux x86-64 CMake C++23 拆前与拆后、拆后 CMake C++26 模块及 C++23 ASan/UBSan 各 CTest 196 通过。拆后 mcpp C++26 192 通过、Python 22 通过、模块探针 11 → 21 → 22。均跳过外部签名 1 项；195 项 Catch2 注册一致（2 隐藏仅列出），三套常规构建均覆盖 140 个生产和工具 `.cpp`。C++26 模块下 14 项回环和 CLI 回归各连续通过 10 次。354 个 C/C++ 文件无依赖违规、无超过 600 行；仅合成与本机回环，未真实登录。
- [x] `tools/qqnt_onebot.cpp` 1153 → 18 行；配置和参数、管理监听、控制台、会话启动、停止信号和有序清理独立，最大 301 行。`test_config_integration.py` 拆前后 4 例通过，含 CLI 覆盖和检查优先级，管理回环另 9 例通过。
  - 本批入口、Milky 和二维码以 `44906c9` 的用例在原实现上验证。Linux x86-64 拆后 mcpp C++26 和 CMake C++26 模块、C++23 非模块均编译 124 个生产及工具 `.cpp`，189 项 Catch2 注册一致（2 隐藏仅列出）；mcpp 186 通过、Python 22 通过，两套 CTest 各 190 通过；均跳过外部签名 1 项。依赖检查 317 文件无违规。
- [x] `src/protocol/contact_services.cpp` 1027 → 234 行，按好友同步、群目录与成员、陌生人、好友申请、群通知分责，最大 234 行。`[contacts_split]` 拆前后 7 例通过，覆盖分页、不透明字段、UID/UIN 和错误层次。
- [x] `src/protocol/rich_media.cpp` 934 → 237 行，元数据、上传下载请求、响应及投递扩展独立，最大 303 行。`[rich_split]` 拆前后 8 例通过，覆盖场景字节、原始 IndexNode、缩略图和 rkey。
- [x] `tools/qqnt_probe.cpp` 792 → 21 行；参数、离线自检、连接、签名、心跳、QR 观察和结果解析分责，最大 221 行。`test_probe_integration.py` 拆前后 9 例通过，含离线帧和非法参数。
- [x] `src/msf/sso_transport.cpp` 779 → 540 行；帧及凭据归 `SsoFrameCodec`，序号关联、取消、超时归 `SsoPendingRequests`。复查后保留连接生命周期与公开异步入口在一起，避免多处持有连接。`[msf_split]` 拆前后 1 例通过，覆盖取消、过期、序号复用。
- [x] `src/sign/qsign_client.cpp` 736 → 135 行，分开 HTTP 传输与取消、数据转换与错误映射，最大 393 行。`[sign_split]` 拆前后 1 例通过，验证按 ID 取消不干扰其他请求的超时。
- [x] `src/milky/server.cpp` 733 → 266 行，保留 Milky 传输与启停；API 路由和协议适配独立，历史回调用弱引用与代次取消，最大 301 行。`[milky_split]` 拆前后 3 例通过，覆盖鉴权、参数和只读事件连接关闭。
- [x] `src/wtlogin/trans_emp.cpp` 清单基线 695 行（`48bfd0c` 为 694 行）→ 237 行；分开 QR 请求、登录请求、公共封装和响应解析，最大 287 行。`[trans_split]` 拆前后 2 例通过，对照确认字段、签名长度边界和时间戳截断。
- [x] `src/protocol/group_fs.cpp` 689 → 109 行，目录与文件变更、列表与配额、传输、离线文件、Highway 扩展和群提醒额度分开，最大 160 行。`[fs_split]` 拆前后 7 例通过，覆盖字段、计数和有符号错误码。
- [x] `src/util/qr_code.cpp` 643 → 36 行，分开码字与纠错、矩阵布局、终端及 PNG 渲染，最大 342 行。`[qr_split]` 拆前后 4 例通过，对照合成码字、容量边界、终端字形及 PNG 解压像素。
- [x] `src/runtime/media_pipeline.cpp` 从 627 行降到 198 行，保留发送编排；上传实现 `media_upload.cpp` 363 行，来源解析 `forward_sources.hpp` 39 行，适配器 `forward_nodes.cpp` 103 行。Linux x86-64 拆前补两例后 Catch2 113 通过；拆后 mcpp C++26 的 Catch2 116 通过、Python 19 通过，CMake C++23 的 CTest 120 通过，各跳过 1 项外部服务。

### 测试

- [x] probe 和 13 处测试交由 `EventLoopThread` 持有事件循环并负责停止、等待；客户端先析构，背压计数在循环退出后读取。`ccc8bca` 下用 C++23 TSan 同时编译 QQNT 和 Trantor，3 个会话／签名用例和 probe 的回环超时场景均报 `EventLoop::wakeup` 写入与析构关闭描述符竞态。未增加休眠、重试或抑制规则。
  - 修复后 Linux x86-64 TSan 完整 CTest 201 通过；`ctest --repeat until-fail:10 -R 'qqnt_probe_integration|Heartbeat.Alive timeout|Rejected restored session|qsign optional channel|SSO correlates explicit'` 共 50 次通过。C++23 ASan/UBSan、CMake C++23 非模块及 C++26 模块各 CTest 201 通过；mcpp C++26 Catch2 197 通过、Python 22 通过。完整套件各跳过 1 项外部签名；不代替第 6 节发布矩阵与性能验收。

- [x] `MockMsfRuntimeServer` 的帧校验不再从事件循环调用 Catch2。保留各字段检查，失败只记录静态阶段名，五个调用场景都在测试线程断言。#44 的 GCC 模块 CI 曾在 `[msf_split]` 触发 Catch2 `OutputRedirect` 断言，本地改前 300 次未复现，不能据此断言唯一原因；改后 C++26 模块 300 次通过，CMake 两条路径各 CTest 198 通过、1 外部签名跳过。

- [x] 反向 WebSocket 的分片状态随连接保留，重连前清空。`test_onebot_reverse_ws.cpp` 用 Ping/Pong 分隔两次读取，再用完整动作标记回复序列结束。`ad71456` 同一连接只收到 `[2]`；仅保留状态而不重置会在重连后收到 `[1, 2]`。修复后同一连接为 `[1, 2]`、重连后为 `[2]`，Linux x86-64 CMake C++26 模块与 C++23 非模块各连跑 30 轮通过，完整 CTest 各 139 通过。mcpp C++26 135 通过、Python 19 通过，各构建跳过 1 项外部服务。

- [x] 本地备用 DNS 测试移到 `test_backup_dns.cpp`（212 行）。C++23 和 C++26 均复现过先选 UDP 端口后 TCP 绑定失败；改为先保留 TCP 端口，仅当同号 UDP 已占用时换一对。Linux x86-64 CMake 模块构建 `ctest -R 'numeric backup DNS' --repeat until-fail:100` 全过，覆盖正常、假 IP 和截断转 TCP；另在临时副本强制首次 UDP 冲突，三场景通过。mcpp 拆前后默认测试名一致，Catch2 119 通过、Python 19 通过，CMake C++23 非模块与 C++26 模块 CTest 各 123 通过，均跳过 1 项外部服务。

- [x] `tests/test_session_lifecycle.cpp`（独立 DNS 后 1410 行）拆为事件日志、协议、登录生命周期、重连和安全通道测试，最大 272 行。回环夹具组装 MSF、登录应答、签名和通道模拟，测试拥有事件循环。还原 76 处夹具访问后，12 个用例与 `6dde28f` 逐字一致。Linux x86-64 mcpp C++26、CMake C++26 模块和 C++23 非模块拆前后注册名称、标签一致（126 项含 2 个隐藏用例，只列出未执行）；mcpp 123 通过、Python 19 通过，两种 CMake 各 CTest 127 通过，各跳过 1 项外部服务。
- [x] `tests/test_onebot11_server.cpp`（1085）保留 HTTP 动作到正向 WebSocket 事件的完整场景，CQ、管理接口、独立事件用例分开；传输和模拟 MSF 各有夹具，复用消息测试的 SSO 应答构造。最大 376 行，`dbd8a57` 的 6 个测试体逐字保留。Linux x86-64 mcpp C++26、CMake C++26 模块和 C++23 非模块拆前后均注册 126 项（名称与标签一致，2 项隐藏测试只列出）。mcpp 123 通过、Python 19 通过，两种 CMake 各 CTest 127 通过，各跳过 1 项外部服务。
- [x] `tests/test_messaging_and_contacts.cpp`（839）拆为联系人编解码、消息编解码和 BotClient 消息行为三个测试文件，推送样本与本地模拟服务分离，最大 358 行。相对 `c8d7b57`，5 个测试体逐字保留各一次，119 个 Catch2 注册（含 2 个只列出未执行的隐藏用例）不变。Linux x86-64 拆前后 CMake C++23 CTest 均 120 通过，拆后 mcpp C++26 Catch2 116 通过、Python 19 通过，各跳过 1 项外部服务。
- [x] `tests/test_wtlogin.cpp`（688）拆为二维码申请与回包、轮询、登录交换三组，共用十六进制夹具，最大 259 行。相对 `6dde28f`，10 个测试体逐字保留。Linux x86-64 mcpp C++26 和 CMake C++26 模块、C++23 非模块拆前后 Catch2 注册名称和标签均一致（126 项，含 2 个只列出未执行的隐藏用例）。mcpp Catch2 123 通过、Python 19 通过，两种 CMake 各 CTest 127 通过，各跳过 1 项外部服务。
- [x] `tests/test_media_stack.cpp` 从 649 行降到 318 行（本批最大），保留媒体编码和图片转发。资源加载、Highway 上传、Qzone、社交命令各自独立，存储往返归入 `test_credentials.cpp`。以 `4333abe` 为基线，26 个测试体逐字保留且各出现一次；两套 Catch2 可执行文件拆前、拆后 `--list-tests --verbosity quiet` 排序结果相同（112 项）。Linux x86-64 mcpp 111 通过，CMake C++23 CTest 115 通过，各跳过 1 项外部服务。

## 5. 按收益使用 C++26

- [x] 核查 `span::at`、饱和转换和 `from_chars`：见[工具链与行为约束](../cpp26.md)。相对 `3c989f0`，`test_codec.cpp` 的截断和溢出、`test_media_stack.cpp` 的饱和边界、`test_http_transport.cpp` 的 `4abc` 拒绝用例仍通过。Linux GCC 16.2 实测 `from_chars_result` 可转布尔，但不会代替完整消费检查，现有解析不改。
- [ ] 区分同步借用与异步持有的回调；只在不逃逸且可调用性明确的场景试用 `function_ref`，覆盖空回调、取消和销毁。
- [ ] 只对有严格容量上限的集合试用 `inplace_vector`；验证满容量行为、完整消息计数和分配变化。没有收益则记录结论，不强行替换。
- [ ] 评估反射和执行器的工具链覆盖与收益。仅在隔离样例中比较，不把试验性能力变成业务层或发布的硬依赖。

## 6. 发布前验收

按 [C++26 迁移与回滚](../cpp26.md) 执行。同一提交在四个目标上连续通过两轮 C++26 构建和原生验证，核对架构、依赖、CLI、临时配置、打包和行为差异。分别记录原生执行与交叉构建，不用模拟结果代替原生验收。

同一提交 `03624cd` 的 [第一轮](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50477820473) 和 [第二轮](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50479573384) 均从分支手动触发，四目标均成功，未发布。逐轮核对 4 份构建记录的版本、源码提交、工具链、依赖和 5 个归档的 SHA-256。候选验证运行解压后的 `--help`、配置、管理和消息回环；[完整原生 CTest](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50477862083) 单独执行，不把打包任务算作第二次全套 CTest。

- [x] Linux x86-64 候选包原生验证。两轮各 15 例通过，解压的主程序 SHA-256 两轮一致。下载复核 ELF 和依赖，重新运行配置测试 4 项通过。
- [x] Linux ARM64 候选包原生验证。两轮各 15 例通过，解压的主程序 SHA-256 两轮一致。复核 ELF AArch64，两个 Linux 目标均只依赖 libc 和加载器，最高所需 GLIBC 符号版本为 2.38。
- [x] Windows x86-64 主程序候选包原生验证。两轮 GCC 16.2 解包测试各 13 通过、2 项 POSIX 信号测试跳过，PE 架构和依赖检查通过。
- [ ] Windows x86-64 一键运行包原生验证。两轮均核对归档 CRC、内置 Python、WebUI、启动脚本和主程序与独立包逐字节一致。尚未实际双击启动或复测回滚。
- [x] Windows ARM64 候选包原生验证（旧 CMake/vcpkg 路径历史记录）。使用实验版原生 GCC 17.0.0 和静态运行时，[跨模块异常和线程探针](https://github.com/xiaojiang233/DeepSukiQQNT/actions/runs/50456718822/job/155686826383) 及完整原生回归通过。两轮解包测试各 13 通过、2 项 POSIX 信号测试跳过。复核 PE 为 ARM64，无编译器或第三方运行库依赖；该记录不替代当前 mcpp 迁移后的 ARM64 验证。
- [ ] Docker 构建、启动与回滚验证；确认复用配置不会重置设备标识。
- [ ] 分别运行 ASan/UBSan 和 TSan，复测断连、并发取消和退出；对照第 0 节构建指标与运行性能，解释回退。
  - Linux x86-64 GCC 16.2.1 下 `-O0` 分别启用 `-fsanitize=address,undefined` 和 `-fsanitize=thread`，`53c8f10` 的完整 CTest 各 212 通过、跳过外部签名 1 项；[两个 CLI 的构建复测](../build-baseline.md#统一-c26-模块后的复测) 已完成，新增[协议迁移前后消息回环对照](../build-baseline.md#消息协议模块迁移前后的回环对照)，不代表真实网络或全部运行路径。未隔离并发压测的连接超时尚未定位，保留此项。
- [ ] 单独评审生产默认值变更，更新开发、部署和回滚文档；回滚使用之前验收的整套产物，不在当前源码切换标准。

## 复查文件体量

在仓库根目录执行，统计已跟踪和未被忽略的新增 C++ 文件，含空行和注释。对照第 4 节基线时在 `3e401d8` 快照运行。

```sh
python3 - <<'PY'
from pathlib import Path
from subprocess import check_output

for name in check_output(['git', 'ls-files', '-co', '--exclude-standard', '-z', 'qqnt']).decode().split('\0'):
    path = Path(name)
    if path.suffix.lower() not in {'.cpp', '.cppm', '.cc', '.cxx', '.cxxm', '.ixx', '.hh', '.hpp', '.hxx', '.h'}:
        continue
    if path.is_file() and (lines := len(path.read_bytes().splitlines())) > 600:
        print(lines, name)
PY
```
