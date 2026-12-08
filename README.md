# AlwaysOnTop Lite

> 抽取自 [Microsoft PowerToys](https://github.com/microsoft/PowerToys) 的纯原生 C++ 轻量独立窗口置顶工具 —— 只要 AlwaysOnTop，不要全家桶。  
> A standalone, ultra-lightweight (~320 KB) native Win32/Direct2D C++ window pinning utility extracted directly from Microsoft PowerToys' AlwaysOnTop module.

---

## 为什么做这个？ / Why?

Microsoft PowerToys 的 **Always on Top**（始终置顶）非常好用，但为了这一个功能需要安装数百 MB 的 PowerToys 套件与常驻多个后台进程。

**AlwaysOnTop Lite** 直接抽取 PowerToys 开源的 `AlwaysOnTop` 核心 C++ 代码，彻底剥离 PowerToys Runner、WinUI 3、WinRT、遥测（ETW Telemetry）与日志依赖，补上一个极简原生 Win32 托盘与设置界面，最终编译为一个 **仅约 321 KB、私有内存 ~1.8 MB、零外部 DLL 依赖** 的单文件绿色程序。

| 对比项 | Microsoft PowerToys 完整版 | AlwaysOnTop Lite |
| :--- | :---: | :---: |
| 安装体积 | ~350+ MB | **~321 KB 单文件绿色版** |
| 常驻私有内存 | ~150+ MB | **~1.8 MB** |
| 外部运行库依赖 | .NET / WinAppSDK / WinUI 3 | **无（仅系统内置 Win32/UCRT/D2D1）** |
| 原版核心功能（置顶/圆角边框/DPI/透明度/音效） | 支持 | **完整保留** |

---

## 功能特性 / Features

- **一键窗口置顶**：默认 `Win + Ctrl + T` 置顶或取消置顶当前活动窗口。
- **置顶窗口透明度调节**：默认 `Win + Ctrl + +` / `Win + Ctrl + -` 以 10% 步进调整已置顶窗口不透明度（20% ~ 100%），取消置顶或退出时自动还原原始窗口状态。
- **Direct2D 硬件抗锯齿高亮边框**：完整保留 PowerToys 原版 `FrameDrawer` 与 `WindowBorder` 渲染逻辑：
  - 支持 **Windows 11 圆角自动匹配**
  - 支持 **跟随 Windows 系统主题色** 或自定义调色板颜色
  - 支持调节边框粗细（1 ~ 20 px）与边框不透明度（10% ~ 100%）
  - 支持多显示器独立 DPI 缩放（Per-Monitor V2）
- **原版细节体验**：
  - 多虚拟桌面感知（切换桌面自动隐藏/恢复边框）
  - 最小化/恢复自动同步，防止系统或应用意外重置 Topmost 状态
  - 全屏游戏模式（D3D Fullscreen）自动禁用
  - 自定义排除应用列表（按进程名或窗口标题匹配）
  - 可选置顶/取消/调透明度提示音（使用 Windows 系统自带提示音）
  - 可选在任意窗口标题栏右键系统菜单中添加「始终置顶」项
- **轻量原生交互**：
  - 系统托盘常驻：左键打开设置窗口，右键快捷切换边框/提示音/系统菜单项/开机自启/取消全部置顶
  - 重复运行 exe 自动唤起已运行实例的设置窗口
  - 绿色便携配置：默认读写同目录下的 `settings.json`（若目录不可写则自动回退到 `%LOCALAPPDATA%\AlwaysOnTopLite\settings.json`）

---

## 下载与使用 / Download & Usage

1. 前往本仓库右侧 **Releases** 页面下载 `AlwaysOnTopLite.exe`（或 `AlwaysOnTopLite-v1.0.0-win64.zip`）。
2. 双击运行即可在右下角系统托盘常驻，无需安装。
3. **默认快捷键**（均可在托盘 → 设置中直接按键录入修改）：
   - `Win + Ctrl + T`：置顶 / 取消置顶当前窗口
   - `Win + Ctrl + +`：增加当前置顶窗口不透明度
   - `Win + Ctrl + -`：降低当前置顶窗口不透明度

> 提示：如需置顶以「管理员身份」运行的窗口（如任务管理器、管理员终端），请同样以管理员身份运行 `AlwaysOnTopLite.exe`（受 Windows UIPI 安全机制限制）。

---

## 从源码编译 / Build from Source

使用 [llvm-mingw](https://github.com/mstorsjo/llvm-mingw/releases)（UCRT x86_64）或 MSYS2 UCRT64 Clang：

1. 将 `llvm-mingw-*-ucrt-x86_64.zip` 解压到项目根目录的 `tools/` 文件夹下（或确保 `clang++` 在 `PATH` 中）。
2. 运行一键构建脚本：
   ```powershell
   powershell -ExecutionPolicy Bypass -File .\build.ps1
   ```
3. 产物将输出至 `dist\AlwaysOnTopLite.exe`。

---

## 致谢与开源协议 / Credits & License

- 核心置顶、WinEvent 追踪、Direct2D 边框渲染、圆角检测、虚拟桌面感知与透明度控制逻辑均抽取改编自 [Microsoft PowerToys (`src/modules/alwaysontop`)](https://github.com/microsoft/PowerToys/tree/main/src/modules/alwaysontop)。
- 本项目遵循 **MIT License** 开源，详见 [LICENSE](LICENSE) 与 [LICENSE-PowerToys.txt](LICENSE-PowerToys.txt)。
