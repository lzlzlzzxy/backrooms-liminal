# Third-party notices / 第三方组件说明

本项目为课程作业，**自己编写**的部分包括：`src/`、`shaders/`、`scripts/`、`docs/`（文字与截图）以及 `CMakeLists.txt`、`build.bat`、`run.bat` 等工程文件。
`third_party/` 中的代码来自课程提供的“上机准备”环境包（版本与课程包一致），仅作为依赖库使用，未修改其功能：

| 组件 | 版本 / 来源 | 许可 | 本仓库中的许可文件 |
|---|---|---|---|
| GLFW | 3.4，`glfw-3.4.zip`（课程环境包，取自 glfw.org 源码包） | zlib/libpng（MIT 风格） | `third_party/glfw/LICENSE.md` |
| GLM | 0.9.8.5，`glm-0.9.8.5.zip`（课程环境包） | Happy Bunny License (Modified MIT) / MIT | `third_party/glm/COPYING.md` |
| GLAD | 0.1.36 生成的 OpenGL 3.3 Core loader，`glad.zip`（课程环境包，glad.dav1d.de 风格） | 生成代码保留 MIT 风格声明 | 声明位于 `third_party/glad/src/glad.c` 与 `third_party/glad/include/KHR/khrplatform.h` 文件头 |
| `include/Camera.h`、`include/Shader.h` | 课程“上机准备.zip/头文件/” | 课程教学材料 | —（仅供本课程作业使用；`Camera.h` 仅清理了文件末尾误粘的 `#pragma once`） |

## GLFW license summary

Copyright (c) 2002-2006 Marcus Geelnard
Copyright (c) 2006-2019 Camilla Löwy

This software is provided 'as-is', without any express or implied warranty. In no event will the authors be held liable for any damages arising from the use of this software.
Permission is granted to anyone to use this software for any purpose, including commercial applications, and to alter it and redistribute it freely, subject to the conditions in `third_party/glfw/LICENSE.md`.

## GLM license summary

OpenGL Mathematics (GLM) — Copyright (c) 2005-2024 G-Truc Creation.
GLM can be distributed and/or modified under the terms of either the Happy Bunny License or the MIT License; the full text is in `third_party/glm/COPYING.md`.

## Runtime

Released builds use the MSVC static runtime (`/MT`) and statically link GLFW/GLAD; no third-party runtime DLL is shipped except Windows system OpenGL/User32/GDI libraries.
