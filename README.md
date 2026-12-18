# EasyDesk

基于 **Moonlight-Qt（原生 Qt6 源码二开） + EasyTier（P2P 组网） + Apollo / Sunshine（低延迟被控服务）** 的开源、免费、免设备码、免动态密码 P2P 远程桌面整合方案。

---

## 核心特性

- **双模式一键无缝切换（无需重启，完美共存已有 EasyTier）**：
  - **EasyTier 独立组网模式**：使用隔离 RPC 端口（`15898`）、系统动态监听端口（`0`）与独立进程名（`easydesk-et-core`），与电脑已有 EasyTier 零端口/进程冲突；输入自建 VPS 与用户名/密码即可 P2P 发现并直连全账号设备。
  - **内网 / 复用已有组网模式**：不启动内置 EasyTier，自动发现局域网主机（mDNS）+ **只读复用本机现有 EasyTier（默认端口 `15888`，可自定义）的节点列表** + 支持直接手动添加内网/虚拟网 IP。
- **账号密码直连**：本地通过 PBKDF2-HMAC-SHA256 派生高熵加密网络与 API 凭据，无需额外数据库或账号服务器。
- **自动发现所有机器**：实时展示所有在线的 Windows / Linux 设备、**P2P 直连 / VPS 中继 / 内网直连** 徽章与实时延迟，并本地记住离线设备历史。
- **首次无感免 PIN 自动配对**：点击未配对设备时自动触发 Moonlight 握手并通过加密通道向目标机 `47990/api/pin` 提交 PIN 码，点一下直接在本窗口无缝全屏进入远程桌面（内网免登录模式自动降级为传统 4 位 PIN 弹窗）。
- **配置中心**：在一个原生界面里同时修改主控串流参数、本机被控服务参数（Apollo/Sunshine）以及网络共存/复用端口配置。
- **安卓端无缝兼容**：底层保持 100% 标准 EasyTier 协议，安卓手机直接使用开源 **Moonlight V+** 填入 GUI 展示的组网参数即可连接，并支持在 PC 端远程代输安卓配对 PIN 码。

---

## 快速开始

### 1. 在你的 Linux VPS 上部署私有 EasyTier 节点（仅需 1 条命令）

```bash
sudo bash deploy/vps-install.sh --port 11010
```

*(支持 `--docker` 使用容器运行；请确保云服务器安全组放行 `TCP 11010` 和 `UDP 11010`。)*

### 2. Windows 电脑（一键安装包）

下载 GitHub Actions 构建的 **`EasyDesk-Setup-x64.exe`** 运行安装：
- 默认同时安装原生 Qt6 **EasyDesk 客户端 + EasyTier**，并可选静默安装 **Apollo（带虚拟显示器驱动，支持关屏/无显示器与锁屏 UAC 远程）**。
- 打开 EasyDesk → 输入 `VPS 地址` + `用户名` + `密码` → 在「配置中心」点击 **一键配置 / 同步开机被控服务**，即可让本机开机随时被控，并立即在设备列表中一键连接你的其他机器。

### 3. Linux 电脑（AppImage + 一键被控脚本）

- **主控端**：直接赋予可执行权限运行 **`EasyDesk-x86_64.AppImage`**。
- **纯被控端 / 开机无人值守**：直接在 GUI「配置中心」点击一键配置，或在终端运行：
  ```bash
  sudo bash deploy/linux-host-install.sh \
    --vps tcp://<你的VPS_IP>:11010 \
    --user <用户名> \
    --password <密码>
  ```

### 4. 安卓手机连接（Moonlight V+）

1. 在安卓手机安装开源 **Moonlight V+**（内置 EasyTier）。
2. 在 PC 端 EasyDesk 点击顶部 **「安卓 Moonlight V+」**，复制 VPS 地址、派生网络名称与网络密钥填入手机端。
3. 手机首次点击某台电脑弹出 4 位 PIN 码时，可在 PC 端 EasyDesk 的同一弹窗内直接输入 PIN 完成远程授权。

---

## 项目结构

```text
├── overlay/app/easydesk/       # EasyDesk C++/Qt6 核心模块与 QML 原生界面
├── scripts/
│   ├── apply-easydesk-overlay.py  # 将 EasyDesk 二开模块幂等注入 Moonlight-Qt 源码
│   ├── build-linux-appimage.sh    # Linux 编译 + 单元测试 + AppImage 打包脚本
│   └── derive_credentials.py      # 跨语言 PBKDF2 凭证派生参考脚本
├── tests/                      # QtTest 单元测试（凭证派生、Peer 解析、设备排序）
├── deploy/
│   ├── vps-install.sh             # VPS 私有 EasyTier 节点一键部署脚本
│   └── linux-host-install.sh      # Linux 被控端 EasyTier + Sunshine 一键服务脚本
├── packaging/windows/
│   ├── easydesk.nsi               # Windows 单一 .exe NSIS 安装包脚本
│   └── easydesk-host-config.ps1   # Windows SYSTEM 服务与防火墙配置助手
├── .github/workflows/
│   └── build-easydesk.yml         # 自动编译 Windows .exe 与 Linux AppImage
└── docs/plans/                 # 架构设计与实施计划文档
```

---

## 开源许可

本项目基于 **Moonlight-Qt (GPLv3)** 二次开发，搭配 **Apollo / Sunshine (GPLv3)** 与 **EasyTier (Apache-2.0)**，整体遵循 **GPLv3** 开源协议。
