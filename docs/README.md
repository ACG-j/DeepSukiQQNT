# 文档索引

## 构建、工具链与发布

- [使用 mcpp 开发 DeepSukiQQNT](mcpp.md)：托管依赖、构建运行、测试、CI 复现与 OpenKal 打包说明。
- [QQNT C++26 工具链说明](cpp26.md)：LLVM/Clang + `libc++` 四平台基线、语言特性约束与回滚方式。
- [QQNT 版本与发布规则](versioning.md)：版本号唯一来源、SemVer 约定与 Release 流程。

## 配置、接口与部署

- [QQNT 配置参考手册](../qqnt/CONFIGURATION.md)：OneBot 11 端点、消息格式、代理、二维码与管理接口。
- [能力矩阵](../qqnt/FEATURE_PARITY.md)：已支持与未支持动作（`1404`）及协议边界。
- [QQ 空间扩展](../qqnt/QZONE.md)：实验性 `qzone_*` Web CGI 动作说明。
- [WebUI 控制台](../webui/README.md)：React + `aiohttp` + SQLite 控制台使用说明。
- [Docker 部署说明](../deploy/qqnt/README.md)：容器编排、持久化卷与网络日志配置。
- [OpenKal 运行包](../deploy/openkal/README.md)：跨平台免依赖启动脚本说明。
- [开发与部署约定](../AGENTS.md)：仓库规范与自动化部署流程。

## 历史记录

- [构建基线观测（历史）](build-baseline.md)：模块迁移前后的单机构建耗时与回环延迟对照。
- [现代化执行清单（归档）](archive/modernization.md)：早期迁移过程与验收日志。
