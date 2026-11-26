# BlakQtScrcpy 调试专用版

BlakQtScrcpy 是基于开源项目 [QtScrcpy](https://github.com/barry-ran/QtScrcpy) 修改的 Android 远程调试投屏工具。本项目保留 QtScrcpy 的 USB / 无线投屏、鼠标键盘控制、截图、录屏、剪贴板同步等基础能力，并针对多设备调试、局域网 ADB 扫描、包目录文件管理和安装包调试做了定制增强。

> 当前 Windows 可执行文件名称：`调试专用版V1.2.exe`

## 主要功能

- Android 设备实时投屏与远程控制
- USB / 无线 ADB 连接
- 支持域名或 IP 连接，例如 `baidu.com:57004`
- 局域网 ADB 扫描，支持输入 `192.168.50.*` 扫描 `192.168.50.2-254`
- 扫描过程显示进度，扫描到的设备会实时列出
- 一键断开当前列表中的无线 ADB 设备
- 无线 IP 历史记录，支持单条删除
- 优先使用当前系统正在运行的 `adb.exe`，减少 ADB server 被重启导致设备断开的情况
- 拖拽任意后缀安装包到远程窗口安装，自动按 APK 处理
- 右侧工具栏支持“安装应用”按钮，选择任意安装包文件后安装
- 远程窗口右侧工具栏可锁定，也可从标题栏左上角菜单切换为可拖动模式
- 指定包名文件管理，支持浏览 `/sdcard/Android/data/<package>` 下文件
- 文件管理支持上传、下载、右键删除、多选批量下载和删除
- 删除操作限制在 `/sdcard/Android/data/` 路径下，避免误删其他目录
- 优化剪贴板同步与中文粘贴体验

## 下载

自动构建产物会发布到 GitHub Release：

- [Latest Release](https://github.com/BlakQi/BlakQtScrcpy/releases/tag/latest)
- [Actions 构建记录](https://github.com/BlakQi/BlakQtScrcpy/actions)

Release 中的 `BlakQtScrcpy-win-x64.zip` 包含 Windows x64 可执行文件和运行依赖。

## 使用说明

图文操作指南：[简体中文](docs/USER_GUIDE_zh.md) | [English](docs/USER_GUIDE_en.md)，包含设备连接、网段扫描和 APK 安装。

离线阅读：[中文 HTML](docs/USER_GUIDE_zh.html) | [English HTML](docs/USER_GUIDE_en.html)。

在“启用精简模式”旁的语言下拉框选择简体中文或 English，界面即时切换并保存选择。

1. 在 Android 设备中开启开发者选项和 USB 调试。
2. 使用 USB 或无线 ADB 将设备连接到电脑。
3. 启动 `调试专用版V1.2.exe`。
4. 点击刷新设备列表，选择设备后启动服务。
5. 无线连接可以直接输入 IP、域名或 `host:port`。

### 局域网扫描

在无线区域点击扫描，输入网段：

```text
192.168.50.*
192.168.50.0/24
192.168.50
```

程序会并发尝试连接网段内可能存在 ADB 的设备，并在窗口中显示进度和结果。

### 侧边栏文件管理

远程窗口右侧工具栏中的文件按钮会打开包目录文件管理窗口。默认优先显示 `com.gzandea.` 开头的包名，并默认进入：

```text
/sdcard/Android/data/com.gzandea.andeabookv2
```

可以手动修改路径，双击目录进入，右键或使用按钮上传、下载、删除文件。

### 工具栏锁定 / 可拖动

点击远程窗口左上角标题图标，在菜单中选择：

- `侧栏锁定`：侧栏固定在远程窗口右侧
- `侧栏可拖`：侧栏可以拖出并调整大小，适合小屏幕使用

## 本地构建

推荐 Windows + Visual Studio 2022 + Qt 5.15.2 MSVC x64。

```powershell
cmake -S . -B ci/build_temp/win-x64-release -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release
cmake --build ci/build_temp/win-x64-release --config Release --parallel
```

构建完成后，输出目录为：

```text
output/x64/Release/
```

## 自动构建与发布

仓库已配置 GitHub Actions：

```text
.github/workflows/windows.yml
```

推送到 `main` 后会自动构建 Windows x64 Release 包，并更新 `latest` Release。也可以在 Actions 页面手动触发构建。

## 项目结构

```text
QtScrcpy/                         主程序源码
QtScrcpy/ui/                      主窗口、远程窗口、工具栏和文件管理 UI
QtScrcpy/QtScrcpyCore/            ADB、设备连接、控制与文件处理核心
QtScrcpy/res/                     图标、样式、翻译和资源文件
keymap/                           键鼠映射脚本
config/                           默认配置
ci/                               构建与发布脚本
```

本地构建产物 `output/`、`publish/`、`ci/build_temp*` 不提交到仓库。

## 致谢

本项目基于 [QtScrcpy](https://github.com/barry-ran/QtScrcpy) 修改。QtScrcpy 基于 [scrcpy](https://github.com/Genymobile/scrcpy) 项目实现 Android 设备投屏与控制。感谢原作者和相关开源项目。

## 许可

本项目沿用原项目的开源许可，详见 [LICENSE](LICENSE)。
