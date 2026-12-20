# QQNT 版本和发布

**功能开发按提交追踪，只有准备发布时才改框架版本。** 分支构建可以与已发布包同号，不能按版本号把两者视为同一产物；核对来源提交和校验值。`v0.3.0` 已作为 GitHub 预发布使用，不重新打这个标签，也不把后续提交替换进旧发布。

## 哪个版本代表什么

| 对象 | 权威来源和边界 |
| --- | --- |
| QQNT 框架 | [`kFrameworkVersion`](../qqnt/include/deepsuki/qqnt/version.hpp) 是唯一来源，`deepsuki.qqnt` 导出它。[mcpp 清单](../mcpp.toml) 的 `package.version` 是受检镜像，顶层 vcpkg 清单只描述依赖。标签为 `v` 加该值。 |
| 兼容性 | 关注 CLI、配置、数据迁移、公开 C ABI、OneBot / Milky 和管理 API 的可观察行为。协议版本、API 版本和 ABI 兼容性不能由框架版本推断。C++ 内部模块不是稳定二进制接口，换工具链要重建 BMI、库和程序。 |
| 独立组件 | WebUI 使用自己的 `package.json` 和 `webui-v*` 标签。QSign、QQ 客户端平台标识和第三方依赖各自管理。升级框架不连带改登录平台和签名服务。 |

## 何时升级

采用 [SemVer](https://semver.org/lang/zh-CN/) 的版本排序；`0.x` 阶段额外约定如下：

- 内部拆模块、调整测试或改文档：一般不单独发版，不要求每个 PR 改版本。
- 兼容修复：升 PATCH。旧线仍需维护时，从对应正式标签切 `release/0.y`，只回移经过审核的修复，在该线上升补丁号，同时确保主线具备同一修复。
- 新能力、部署或工具链基线变化、不兼容变更：升 MINOR，PATCH 归零。不兼容项必须说明迁移、回滚和影响范围。C++26 切换建议下一次先做 `0.4.0-rc.1`，验收后另走 `0.4.0`；这不是发版指令。
- 公共接口稳定后再发布 `1.0.0`。此后破坏兼容升 MAJOR，兼容新增升 MINOR，兼容修复升 PATCH。

同一目标版本可按需经过 `alpha.1` → `beta.1` → `rc.1` → 正式版，不强制每阶段都发布。只接受 `X.Y.Z` 和 `X.Y.Z-{alpha,beta,rc}.N`，N 从 1 起，数字不补零；按数值比较，`rc.10` 高于 `rc.2`。提交号记录在包外，不拼进对外版本。

## 发布流程

1. 普通开发只执行 `python3 scripts/qqnt_version.py check`。在专门的版本 PR 中才运行以下命令，并审查两个文件的差异。当前值不一致时先按来源修复镜像；工具拒绝倒退。版本说明放在 `.github/release-notes/v<版本>.md`。

   ```sh
   python3 scripts/qqnt_version.py set 0.4.0-rc.1 --dry-run
   python3 scripts/qqnt_version.py set 0.4.0-rc.1
   python3 scripts/qqnt_version.py check
   python3 scripts/test_release_version.py
   ```

2. 先在分支手动运行 [Release](../.github/workflows/release.yml)。手动运行只产出候选包，不发 GitHub Release。检查四目标原生构建、测试、归档、动态依赖及 [发布前验收清单](modernization.md#6-发布前验收)。每个目标的 `build-<平台>.txt` 记录源码提交、运行编号、编译器、CMake、Trantor 及归档 SHA-256。Linux 和 Windows x64 记录 mcpp 版本、`mcpp.lock` 与原生依赖版本；Windows ARM64 记录 vcpkg 基线、安装包版本、原生编译器归档名和摘要；Windows 一键包另记 Node 和构建时 WebUI 锁文件摘要（在 Linux 上复核时注意 Windows 检出的 CRLF）。记录来源不等于保证逐字节可复现。
3. 经维护者明确批准后，在已验收的提交上创建新标签。先查远端，已存在就停止；禁止强推、挪动或复用。标签、源码和镜像必须一致。合并 PR 本身不发版，不代替验收。
4. 仅新建 `v*` 标签的 push 可进入发布步骤。预发布后缀或历史 `.prerelease` 标记走预发布；高于所有已有 QQNT 正式版本的新正式版才设 Latest，旧线补丁不抢 Latest。已有 Release 不覆盖，创建时要求远端标签存在。发布后核对 `SHA256SUMS.txt` 中的归档和构建记录。仓库端的标签保护和发布不可变设置由维护者单独管理，工作流不能阻止管理员在仓库外强制改写标签。
5. 失败时不要覆盖原产物。回滚使用已核验的上一套兼容包和升级前备份，保留设备标识和配置；涉及不可逆数据迁移时先按对应说明恢复。修复后发新补丁或递增预发布序号。
