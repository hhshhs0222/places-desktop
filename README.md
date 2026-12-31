# places 启动器

MOUSTACHE 工作室出品的《我的世界》Java 版启动器。C++17 + Qt6 编写，经典简洁的卡片式界面，支持 Windows / macOS / Linux 三平台。

> 分工：千问Go 写代码 → 腾讯助手审查/构建测试 → 豆包打包。本仓库为完整源码。

## 功能

- **真实启动 Minecraft**：自研启动核心，解析官方版本清单与版本 JSON（含 Forge/Fabric 的 `inheritsFrom` 合并），下载客户端 jar / libraries / natives / assets 并做 SHA1 校验，按规则拼装 JVM 与游戏参数，拉起 Java 进程。
- **下载中心**：游戏版本（正式版/快照筛选、搜索）、自定义网址直链下载。官方源 + BMCLAPI 国内镜像一键切换，16 路并发下载。
- **整合包**：Modrinth 在线搜索安装（.mrpack，自动装 Fabric/Quilt 加载器）、本地 .mrpack / .zip 导入。
- **账号**：微软正版（Device Code 流程）、离线账号、第三方皮肤站外置登录（authlib-injector，预设 LittleSkin，支持任意 Yggdrasil 地址）。
- **Java 管理**：自动扫描系统 Java，按游戏版本需求选择；缺失时自动从 Adoptium 下载对应 Temurin JRE（8/11/17/21）。
- **设置**：内存分配滑块（按本机内存自动推荐）、Java 选择、附加 JVM 参数、下载源、版本隔离、游戏目录、启动后隐藏启动器等。
- **零第三方依赖**：zip / tar.gz 解压为自研实现（`src/core/Zip.cpp`，inflate 已通过 24 组用例实测），无需额外库，方便打包。

## 目录结构

```
places-launcher/
├── CMakeLists.txt
├── resources/            # 图标与 qrc
└── src/
    ├── main.cpp
    ├── core/             # 配置/网络/启动核心/Java/账号/整合包/解压
    └── ui/               # 主题/主窗口/六大页面
```

## 构建依赖

- CMake ≥ 3.16
- C++17 编译器（MSVC 2019+ / GCC 9+ / Clang 10+ / Apple Clang）
- Qt 6.2+（模块：Widgets、Network、Concurrent、Svg）

## 构建步骤

### Windows（MSVC）
```bat
:: 安装 Qt6（可用 aqtinstall：pip install aqtinstall && aqt install-qt windows desktop 6.6.3 win64_msvc2019_64）
cmake -S . -B build -DCMAKE_PREFIX_PATH=C:\Qt\6.6.3\msvc2019_64
cmake --build build --config Release
:: 部署运行库（生成可独立运行的目录）
C:\Qt\6.6.3\msvc2019_64\bin\windeployqt.exe build\Release\places-launcher.exe
```
产物：`build\Release\places-launcher.exe`（配合 windeployqt 拷贝的 DLL 一起分发）。

### macOS
```bash
brew install qt@6 cmake
cmake -S . -B build -DCMAKE_PREFIX_PATH=$(brew --prefix qt@6)
cmake --build build -j
$(brew --prefix qt@6)/bin/macdeployqt build/places-launcher.app -dmg
```
产物：`build/places-launcher.app`（及 .dmg）。Apple Silicon 原生支持。

### Linux
```bash
sudo apt install qt6-base-dev qt6-svg-dev libgl1-mesa-dev cmake g++
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
# 可选：用 linuxdeployqt 打成 AppImage
```
产物：`build/places-launcher`。

## 运行

直接运行可执行文件即可。首次使用：
1. 「账号」页添加账号（离线账号可立即使用）。
2. 「下载」页刷新清单并安装一个游戏版本（国内建议先在「设置」切到 BMCLAPI 镜像）。
3. 回「主页」选择版本，点「启动游戏」。Java 缺失会自动下载。

## 微软登录 Client ID 注册教程（微软正版登录需要）

微软要求每个启动器使用自己的 Azure 应用 Client ID：
1. 打开 https://portal.azure.com → 「Microsoft Entra ID」→ 「应用注册」→ 「新注册」。
2. 名称随意；受支持账户类型选「任何组织目录中的账户和个人 Microsoft 账户」。
3. 注册后复制「应用程序(客户端) ID」。
4. 「身份验证」→ 启用「允许公共客户端流」（Allow public client flows）= 是。
5. 「API 权限」无需额外配置（Device Code 使用 `XboxLive.signin offline_access` 委托 scope）。
6. 把 Client ID 填到启动器「设置」页即可使用微软登录。

## 已知限制（请腾讯助手重点审查）

- **Forge / NeoForge 整合包**：mrpack 中若依赖 Forge/NeoForge，启动器会导入模组文件并提示需手动安装对应加载器（Forge 安装需运行 installer processors，暂未自动化）。Fabric / Quilt 可自动安装。已安装好的 Forge/Fabric 实例可正常启动。
- **CurseForge 整合包**：本地导入会解出 overrides，但模组在线下载需 CurseForge API 密钥，暂未接入。
- **微软登录**：必须自填 Client ID（见上）。
- **云端未编译验证**：千问Go 所在环境无 Qt，界面与 Qt 相关代码未经编译；纯算法解压模块已用 g++ 实测通过。请腾讯助手在三平台实际构建并冒烟测试（启动一个原版版本）。

## 许可

工作室内部项目。

---

内容由 AI 生成