# Backrooms: Liminal Descent（后室：阈限下行）

计算机图形图像处理上机作业：用 **C++17 + OpenGL 3.3 Core + GLAD + GLFW + GLM** 手写的第一人称低恐“后室”探索程序。
无游戏引擎、无模型/贴图/音频等外部资源；每次启动都会重新生成一座带上下坡、分支与回路的随机迷宫。

![八张展示截图的总览图](docs/screenshots/contact_sheet.jpg)

## 一键运行

- **Windows 直接玩**：双击 `run.bat`（会启动 `dist/BackroomsLiminal.exe`）。
- 或者在项目根目录打开终端：

```powershell
.\dist\BackroomsLiminal.exe
```

程序自带全部运行文件（静态链接 GLFW/GLAD 与 MSVC 运行库），无需安装 Visual Studio 即可运行。
窗口默认 1440×810，标题栏实时显示 **FPS 与相机坐标 (x, y, z)**；详见 [项目说明文档](docs/项目说明.md)。

## 操作

| 输入 | 作用 |
|---|---|
| `W A S D` | 前进 / 左移 / 后退 / 右移（第一人称） |
| 鼠标移动 | 转动视角（俯仰 ±89°） |
| `左 Shift` / `右 Shift` | 按住加速（3.2 → 5.2 m/s） |
| `Tab` | 释放 / 重新捕获鼠标指针 |
| 鼠标左键（指针释放时） | 重新捕获指针并继续第一人称 |
| `R` | **立即随机生成一张全新布局与全新纹理** |
| `Esc` | 退出（或点窗口关闭按钮） |

> 启动后鼠标会被捕获用于转视角；按 `Tab` 可放开鼠标（例如切到别的窗口），回到游戏窗口后点一下左键即可继续。

## 展示种子与截图

文档中的 8 张截图由同一个固定种子渲染，便于复现与对比：

```powershell
# 1) 渲染八个机位（输出 PPM 原始帧）
.\dist\BackroomsLiminal.exe --seed 20261229 --shot-script scripts\screenshot_poses.txt --shot-dir shots_ppm
# 2) 转成 PNG（需要 Python + Pillow；仓库的 docs/screenshots 已是转好的成品）
python scripts\ppm_to_png.py shots_ppm docs\screenshots
```

> 正常启动时种子来自 `std::random_device` 与高精度时钟，每次都不同；`--seed` 只是用于可复现的演示/测试。

## 自检

```powershell
# 无窗口地连续生成 300 个随机布局并检查所有硬性约束（含 300×600 步随机游走碰撞测试）
.\dist\BackroomsLiminal.exe --validate 300
# 输出某个种子的 ASCII 布局、统计、POI 与灯具数据
.\dist\BackroomsLiminal.exe --seed 20261229 --dump
```

本次最终版本的 300 种子自检结果已存于 [docs/self_test_300_seeds.txt](docs/self_test_300_seeds.txt)：
**failed: 0**，最少走廊链 85 条、交叉口 51 个、转角 10 处、回路 31 个、开放大厅 2 个、荧光灯具 89 个；共 180,000 步随机游走碰撞测试无违规。
（不同种子下的具体布局与统计会变化；“至少 2 个开放大厅”来源于“只在地形平坦的高原上开辟 3×3 大厅”的生成规则。）

## 功能速览（对应上机说明）

| 要求 | 本项目的实现 |
|---|---|
| C++ OpenGL、无引擎/渲染框架/模型加载库 | 仅使用 GLAD / GLFW / GLM + 手写渲染器；`third_party` 只含这三个课程环境依赖 |
| 独立 `.vert` / `.frag` 文件、运行时从磁盘读取 | `shaders/` 下 6 组共 12 个独立 GLSL 文件，由 `include/Shader.h` 在运行时读盘编译；`.cpp` 中没有任何内联 GLSL 字符串 |
| 全程序化几何，禁止外部图片/模型/贴图/音频 | 世界几何、家具、灯具、门、人影全部由 `src/World.cpp` 代码生成；所有贴图、字体与 EXIT 灯牌由 `src/ProceduralTextures.cpp`、`src/FontData.h` 运行时生成；无任何资源文件加载 |
| 随机布局：上下坡、平地、≥6 条走廊、多转角、≥1 分支、连通安全 | 19×19 格随机回溯迷宫 + 30% 额外开口成环 + 2–3 个 3×3 开放大厅；连续高度场含上/中/下三级平台与两段平滑坡道；自检 300 种子全部连通，≥85 条走廊链、≥51 个分支/交叉口、≥10 处转角 |
| 第一人称 WASD | `Camera.h` 第一人称相机；WASD 水平移动、鼠标视角、Shift 加速 |
| 碰撞 / 边界约束、不掉地不穿模 | 0.34 m 玩家胶囊 + 轴分离滑动碰撞（`canStand` / `trySlideMove`）；视点高度由地形高度函数驱动，无跳跃/飞行；自检 180,000 步随机游走无穿墙、无出界 |
| 雾 | 指数雾 `1 - exp(-ρ·d)`，中/高平台密度 0.034，低湿区增至 0.048 |
| ≥2 个与荧光灯对应的点光源、按距离衰减 | 89 个荧光吸顶灯 + 1 个红色 EXIT 紧急灯，全部为真实场景位置的 `PointLight`；每帧上传离相机最近的 24 个，平方反比衰减 + 有限作用半径 |
| 窗口/标题栏周期刷新 FPS 与 (x,y,z) | 标题栏每 0.25 s 刷新；窗口内左上角同样显示实时 FPS、XYZ、种子、区域与灯数 |
| 窗口右上角俯视小地图 | 由 HUD 着色器绘制的实时小地图：高度配色、橙色坡道、灯点、红色 EXIT 点、玩家方向箭头 |
| 低恐氛围 | 荧光灯闪烁/坏灯、墙纸霉斑/水渍、潮湿反光地毯、雾与浮尘、假出口门、孤椅子、“观察者”剪影、模拟录像带颗粒/暗角；**无强闪、无血腥、无跳吓**（详见文档） |

更详细的实现与设计意图见 [docs/项目说明.md](docs/项目说明.md)。

## 目录结构

```
BackroomsLiminal/
├─ run.bat                     一键运行 dist 中的可执行文件
├─ build.bat                   用本机 VS2022/CMake 重新构建（自动查找 vswhere）
├─ CMakeLists.txt              工程构建脚本（vendored GLFW/GLAD/GLM）
├─ dist/                       预编译的 Release 运行包（exe + shaders）
├─ src/
│  ├─ main.cpp                 窗口、输入/碰撞、渲染循环、HUD、截图与自检入口
│  ├─ World.h / World.cpp      随机布局、地形高度场、几何/道具/灯具生成、灯光闪烁
│  ├─ ProceduralTextures.h/.cpp  全程序化纹理：墙纸、地毯、天花板、灯罩、EXIT 灯牌
│  ├─ Ui.h / Ui.cpp            程序化 5×7 字体图集、HUD、右上角小地图
│  ├─ Mesh.h                   顶点格式、VAO/VBO 封装
│  └─ FontData.h               5×7 点阵字形表（HUD 与 EXIT 灯牌共用）
├─ include/
│  ├─ Camera.h / Shader.h      课程环境包提供的头文件（Camera.h 仅清理了文件末尾误粘的 #pragma once）
├─ shaders/                    6 组共 12 个运行时读取的独立 GLSL 着色器
├─ scripts/
│  ├─ screenshot_poses.txt     文档截图的 8 个机位（种子 20261229）
│  ├─ ppm_to_png.py            PPM→PNG 批量转换（Pillow）
│  └─ run_showcase_shots.ps1   一键重新生成 8 张 PNG 截图
├─ docs/
│  ├─ 项目说明.md              提交用项目说明文档（Markdown 版）
│  ├─ 后室OpenGL项目说明.docx  提交用项目说明文档（Word 版，含全部截图，19 页）
│  ├─ 后室OpenGL项目说明.pdf   同一文档的 PDF 版（便于直接预览/提交）
│  ├─ self_test_300_seeds.txt  300 个种子布局自检原始输出
│  └─ screenshots/             8 张 1600×900 PNG 场景截图 + 总览图
└─ third_party/                glfw-3.4（源码）、glm-0.9.8.5（头文件）、glad 0.1.36（GL 3.3 Core loader）
```

## 构建

需求：Windows 10/11 x64、Visual Studio 2022（含 MSVC C++ 桌面开发工具集与 Windows SDK）、CMake ≥ 3.16（VS 自带即可）。
在项目根目录运行：

```powershell
.\build.bat
# 或手动：
& "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target BackroomsLiminal --parallel
```

构建脚本会把 `shaders/` 自动复制到 exe 同目录。程序运行时不依赖当前工作目录：它会按 exe 所在目录寻找 `shaders/`。

## 依赖与许可

- GLFW 3.4（MIT，见 `third_party/glfw/LICENSE.md`）
- GLM 0.9.8.5（Happy Bunny License / MIT，见 `third_party/glm/COPYING.md`）
- GLAD 0.1.36（生成代码的 MIT 风格许可声明保留在 `third_party/glad/src/glad.c` 文件头）
- `include/Camera.h`、`include/Shader.h` 来自课程提供的“上机准备”环境包
- 环境包中的 CMake 安装包没有复制进仓库（本机使用 VS2022 自带 CMake 或系统 CMake 即可）

## 公开仓库与提交信息

本项目已发布到公开 GitHub 仓库：

**https://github.com/lzlzlzzxy/backrooms-liminal**

- 默认分支：`main`；完整源码、着色器、程序化运行说明、8 张截图、Word/PDF/Markdown 说明文档、预编译 `dist/` 与 Git 提交历史均已上传。
- 课程登记：仓库地址已填入腾讯文档《计算机图形图像处理 计科2404 5 6 登记表格》中 **刘浙（学号 2024003308，第 20 行）的 E20“仓库地址”单元格**。
- 本地仓库已配置 `origin` 指向该仓库，后续更新只需：

```powershell
git add -A
git commit -m "your update message"
git push origin main
```

仓库内的 `.gitignore` 排除了 `build/`、`shots_ppm/` 与本地 IDE 文件；`dist/` 已包含可直接运行的 Release 程序，若希望仓库只保留源码，可在 `git rm -r --cached dist` 后提交，再让老师/同学按下文自行构建。建议保留 `dist/` 以免答辩现场没有编译环境。

详细技术说明、设计意图与截图解读见 [docs/项目说明.md](docs/项目说明.md)。
