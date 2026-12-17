# EasyDesk — 账号直连 P2P 远程桌面整合方案设计文档

日期：2026-12-17  
状态：已确认（Route A：Moonlight-Qt 源码二开 + EasyTier + Apollo/Sunshine）

---

## 1. 目标与核心体验

打造一套开源、免费、免设备码、免动态密码、随时无人值守的跨平台 P2P 远程桌面软件 **EasyDesk**：

1. **账号密码直连**：只需输入 `VPS 节点地址 + 用户名 + 密码`，自动登录并接入专属加密虚拟局域网。
2. **自动发现设备列表**：实时展示当前账号下所有在线的 Windows / Linux 机器（主机名、虚拟 IP、P2P/中继状态、延迟 ms），同时本地缓存离线历史设备。
3. **无感免 PIN 自动配对**：首次点击一台新机器时，客户端自动完成配对握手并进入远程桌面，无需人去被控端输 PIN 码。
4. **常见配置可视化修改**：在原生 Qt6 界面中直接修改主控端串流参数（分辨率、帧率、码率、编码器、音频、窗口模式）以及本机被控端参数（开机自启/被控开关、虚拟显示器、画质参数）。
5. **多端覆盖与安卓互通**：
   - **Windows**：单一 `EasyDesk-Setup-x64.exe` 安装包（原生 Qt6 主控端 + 后台 `SYSTEM` 服务的 EasyTier 与 Apollo，锁屏/UAC 均可控）。
   - **Linux**：`EasyDesk-x86_64.AppImage`（原生 Qt6 主控端 + 内置 EasyTier，GUI 内支持一键安装/管理本机 `systemd` 被控服务）。
   - **安卓**：零额外开发成本，直接使用开源 **Moonlight V+**（内置标准 EasyTier），通过 PC 端 GUI 展示的参数/二维码即可连入同一网络，并支持在 PC 端代输安卓配对 PIN。
   - **VPS**：极简零数据库架构，一条命令运行私有 `easytier-core` 引导/中继节点。

---

## 2. 架构与进程模型（单软件体验，多进程权限隔离）

```
+-------------------------------------------------------------------+
|                     EasyDesk 原生 Qt6 应用                         |
|  (基于 Moonlight-Qt 源码二开，点击设备在本窗口直接硬件解码串流)        |
|                                                                   |
|  [UI 层 QML]                                                      |
|   ├── EasyDeskBar / LoginDialog   (VPS地址、用户名密码、登录状态)    |
|   ├── PcView (增强设备列表)        (自动发现设备、P2P/延迟、离线缓存)  |
|   ├── EasyDeskSettings            (常用串流配置 + 本机被控服务配置)   |
|   └── MobileCompanionDialog       (Moonlight V+ 参数复制/代输 PIN)  |
|                                                                   |
|  [核心 C++ 模块 (app/easydesk/)]                                   |
|   ├── AuthDerivation              (PBKDF2-SHA256 确定性凭证派生)    |
|   ├── EasyTierManager             (托管 easytier-core / 解析 peer) |
|   ├── AutoPairManager             (原生配对 + HTTPS /api/pin 提交)  |
|   └── HostConfigManager           (本机 Apollo/Sunshine API & 服务) |
+---------------------------+---------------------+-----------------+
                            | RPC / CLI JSON      | HTTPS (47990)
                            v                     v
              +--------------------+   +-------------------------+
              | easytier-core      |   | Apollo (Win) /          |
              | (后台服务/虚拟网卡)  |   | Sunshine (Linux)        |
              | SYSTEM / root      |   | SYSTEM / systemd 服务    |
              +---------+----------+   +-------------------------+
                        |
                        | P2P 直连 (失败时经自建 VPS 中继兜底)
                        v
              +--------------------+
              | 自建 VPS EasyTier   |
              | (tcp/udp :11010)   |
              +--------------------+
```

### 为什么保持多进程隔离？
- **Windows Session 0 隔离**：`EasyTier`（WinTun 虚拟网卡）与 `Apollo`（锁屏界面与 UAC 弹窗捕获）必须作为 `SYSTEM` 系统服务运行；`Moonlight-Qt` 硬件解码渲染必须运行在当前登录桌面会话。
- **Linux AppImage vs Flatpak**：Flatpak 沙盒禁止 `CAP_NET_ADMIN`、`/dev/net/tun` 与 `systemd` 开机服务，因此 Linux 统一采用 **AppImage** + 提权辅助脚本管理本机 `systemd` 被控服务。
- **协议零魔改**：`EasyTier` 保持官方标准协议，确保与安卓 `Moonlight V+` 100% 互通，且可随时跟随上游更新。

---

## 3. 安全与凭证派生规范（`AuthDerivation`）

用户在登录页输入 3 项：`vpsPeerUrl`（例如 `tcp://1.2.3.4:11010`）、`username`、`password`。

为防止公共/私有节点中网络名碰撞并保证跨平台（Windows / Linux / 部署脚本）派生结果完全一致，统一采用标准 **PBKDF2-HMAC-SHA256（100,000 次迭代）**：

| 派生字段 | 派生规则 | 用途 |
| :--- | :--- | :--- |
| `networkName` | `"ed-" + hex(PBKDF2(pwd=username+":"+password, salt="easydesk-net-name-v1", iter=100000, len=12))` | EasyTier `--network-name`（27 字符高熵标识） |
| `networkSecret` | `hex(PBKDF2(pwd=username+":"+password, salt="easydesk-net-secret-v1", iter=100000, len=16))` | EasyTier `--network-secret`（32 字符加密密钥） |
| `hostApiUser` | `"easydesk"` | 本机/远端 Apollo & Sunshine Web API 用户名 |
| `hostApiPass` | `hex(PBKDF2(pwd=username+":"+password, salt="easydesk-host-api-v1", iter=100000, len=16))` | Apollo & Sunshine Web API 密码（`POST /api/pin`, `/api/config`） |

**网络安全边界**：
- EasyTier 强制启用端到端加密（默认开启，禁止 `--disable-encryption`）。
- Apollo / Sunshine 的 `origin_web_ui_allowed` 设为 `lan`（EasyTier DHCP 分配 `10.126.126.0/24` 属于私网段），安装脚本配置系统防火墙，**只允许 EasyTier 虚拟网卡接口/网段访问 `47984–48010`**，禁止公网和物理局域网未授权访问。

---

## 4. 自动发现与免 PIN 自动配对数据流

### 4.1 设备自动发现
1. `EasyTierManager` 以 `--dhcp --network-name <networkName> --network-secret <networkSecret> -p <vpsPeerUrl> --hostname <machineName>` 启动或连接本机 `easytier-core` 服务。
2. 每 3 秒调用 `easytier-cli -o json peer` 解析 peers，提取：`hostname`、`ipv4`（去除 `/24` 后缀）、`cost`（`1` = 直连 P2P，`>1` = 中继）、`lat_ms`、`tunnel_proto`、`nat_type`。
3. 过滤掉中继节点本身（无虚拟 IPv4 或与 VPS 匹配且非被控端）和本机自身 IP。
4. 同步到 `EasyTierDeviceModel`（QML 列表模型）并更新离线历史缓存（保存在 `QSettings` / 本地 JSON）。
5. 自动将发现的在线设备虚拟 IP 注册进 Moonlight 原生的 `ComputerManager::addNewHostManually(ipv4)`，让原生连接状态与图标实时生效。

### 4.2 免 PIN 自动配对流程
1. 用户点击一台在线但 `pairState != Paired` 的设备卡片（或双击直接连接）。
2. `AutoPairManager` 生成一个随机 4 位 PIN 码，同时调用 Moonlight 原生 `ComputerManager::pairHost(computer, pin)` 发起 GameStream 加密握手。
3. 延迟 250ms 后（待目标机 Sunshine/Apollo 进入等待 PIN 状态），`AutoPairManager` 使用派生出的 `hostApiUser:hostApiPass`（HTTP Basic Auth）通过 HTTPS（跳过自签名证书校验，因流量已走 EasyTier 端到端加密隧道）向目标机发送：
   ```http
   POST https://<peer_ipv4>:47990/api/pin
   Content-Type: application/json
   {"pin": "<4位PIN>", "name": "<本机主机名>"}
   ```
4. 若目标机返回 200 且 `status: true`，Moonlight 原生握手立刻完成，状态变为 `Paired`，**自动拉起该主机的桌面串流（`Desktop` / `Virtual Display`）**，全过程无需用户输入任何数字或密码。
5. 若目标机 API 凭据不匹配（例如连接第三方普通 Sunshine 主机），自动优雅降级为传统弹窗显示 PIN 码，允许手动输入。

---

## 5. 构建与交付体系

- **核心源码补丁组织**：采用干净的 overlay + 增量补丁方式维护在仓库中，并在 `10.2.3.177` 上完成完整 C++/Qt6 编译与单元测试。
- **Linux 构建（`10.2.3.177` 本地秒编 + CI）**：`scripts/build-linux-appimage.sh` 自动编译二开 `Moonlight-Qt`、集成 `easytier-core` / `easytier-cli` 与 `deploy/linux-host-install.sh`，通过 `linuxdeploy` + `appimagetool`（`APPIMAGE_EXTRACT_AND_RUN=1`）生成单文件 **`EasyDesk-x86_64.AppImage`**。
- **Windows 构建（GitHub Actions `windows-latest`）**：`.github/workflows/build-easydesk.yml` 使用 MSVC + Qt6 编译二开 `Moonlight-Qt`，自动拉取官方 `EasyTier` Windows 版和 `Apollo` 安装包，经 `packaging/windows/easydesk.nsi` 打包成单文件 **`EasyDesk-Setup-x64.exe`**。
- **VPS 一键部署**：`deploy/vps-install.sh` 自动安装/拉起私有 `easytier-core` systemd 服务或 Docker 容器并输出客户端填写的 `tcp://<VPS_IP>:11010` 地址。
