# DeepSukiQQNT OpenKal 运行包

解压后无需安装编译器、OpenSSL、zlib 或 c-ares，直接双击对应平台的启动脚本即可运行：

- **Windows**：双击 `Start-DeepSuki.bat`
- **macOS**：双击 `Start-DeepSuki.command`（若被 Gatekeeper 拦截，先执行 `xattr -dr com.apple.quarantine .`）
- **Linux**：执行 `./start-deepsuki.sh`

首次启动会自动在 `./data/config.json` 生成默认配置。如需容器部署，参见 `deploy/qqnt/Dockerfile` 与仓库根目录的 `compose.yaml`。
