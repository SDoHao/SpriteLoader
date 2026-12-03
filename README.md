# SpriteLoader
序列帧 PNG 的打包/加载工具与可视化编辑器：把序列帧打包为自定义 SPK 精灵包，供 LÖVE2D 高效加载，并配套 GLFW + OpenGL3 + ImGui 编辑器调整坐标、换色、重新打包。

## 项目目录结构

```text
SpriteLoader/
├── images/                # 资源目录，存放 0.png ~ N.png、pos.txt（不入库）
├── include/
│   ├── file_manager.h
│   ├── lodepng.h          # lodepng PNG 解码库
│   ├── spk_packer.h       # SPK 打包器 + B 精简格式条目结构
│   ├── editor_common.h     # 精灵编辑器：共享数据结构/工具/全局
│   ├── editor_config.h     # 精灵编辑器：记录路径/目录选择
│   ├── editor_camera.h     # 精灵编辑器：相机/缩放/坐标换算
│   ├── editor_loader.h     # 精灵编辑器：加载/保存/打包
│   ├── editor_palette.h    # 精灵编辑器：色盘/换色
│   ├── editor_history.h     # 精灵编辑器：操作历史
│   └── editor_canvas.h      # 精灵编辑器：画布绘制/拖动
├── src/
│   ├── lodepng.cpp
│   ├── spk_packer.cpp
│   ├── sprite_loader.cpp    # Lua C 模块，编译为 sprite_loader.dll
│   ├── sprite_editor.cpp    # 精灵编辑器：入口 + UI 组装
│   ├── editor_config.cpp / editor_camera.cpp / editor_loader.cpp
│   └── editor_palette.cpp / editor_history.cpp / editor_canvas.cpp
├── main.lua               # LÖVE2D 测试脚本，对比 PNG/SPK 加载与帧偏移
├── conf.lua
├── packer.cpp             # CLI 打包器入口
├── .gitignore
└── README.md
```

---

## SPK B 精简格式

打包端与读端必须逐字节一致，条目结构 `#pragma pack(push, 1)`。

**文件头**（5 字节）：

| 字段 | 类型 | 说明 |
|---|---|---|
| `total` | `uint32` | 帧数 |
| `use_offset` | `uint8` | 整包标志：`1`=有偏移，`0`=无偏移；整包统一，不支持同包混排 |

**帧条目**（按整包标志二选一，不存 `offset / data_size / format`）：

- 有偏移 `SpriteEntryOff`（16 B）：`uint32 width, uint32 height, int32 off_x, int32 off_y`
- 无偏移 `SpriteEntryPlain`（8 B）：`uint32 width, uint32 height`

**像素数据**：紧跟条目区，逐帧 RGBA8888 顺序存放；每帧块长 = `width * height * 4`。帧偏移与长度由读端顺序累加推算，包内不再记录。

> ⚠️ 旧格式 SPK 与新读端不兼容，旧包需用新打包器或编辑器重新打包。

---

## 功能说明

1. **`spk_packer.exe`**：CLI 打包工具，读取目录下按数字命名的序列 PNG（`0.png,1.png,...`）；`use_offset=1` 时额外读 `pos.txt` 写入偏移，`use_offset=0` 时条目不存偏移。
   > 文件排序使用**数字自然排序**，不用字符串字典序，保证帧顺序正确。
2. **`sprite_loader.dll`**：LÖVE2D Lua C 扩展，在 Lua 端读取 SPK 包，解析帧头与 RGBA 原始像素；整包偏移标志只在顶层 `frameInfo.use_offset` 回传一份。
3. **`main.lua`**：LÖVE2D 测试程序，左右分屏对比原始 PNG 与 SPK 渲染，输出加载耗时、帧偏移校验；按整包标志决定是否套用偏移换算。
4. **`sprite_editor.exe`**：可视化序列帧编辑器，见下文「精灵编辑器」。

---

# 编译方式

## 方式 1：手动 g++ 编译

> 需要 MinGW-w64 环境，提前准备好 lua5.1 头文件与 love2d 库文件。

### ① 编译打包器 spk_packer.exe

```bash
g++ packer.cpp src/spk_packer.cpp src/lodepng.cpp -o spk_packer.exe -O2 -static-libgcc -std=c++17 -Iinclude
```

CLI 用法：

```bash
spk_packer.exe <输入目录> [输出.spk] [偏移标志 1/0]
```

- 输出文件缺省 `sprites.spk`；偏移标志缺省 `1`（有偏移），传 `0` 打无偏移包。

### ② 编译 Lua 扩展 sprite_loader.dll

```shell
g++ -shared src/sprite_loader.cpp -o sprite_loader.dll ^
  -I"XXX\lua-5.1.4\src" ^
  -L"XXX\love-11.5-win64" ^
  -llua51 -static-libgcc -std=c++17 -Wl,--enable-auto-import
```

把 `-I` / `-L` 路径改成本地 lua5.1 源码与 love2d 目录。love 目录通常只有 `lua51.dll`、无导入归档，链接靠 `-Wl,--enable-auto-import` 直接从 DLL 导符号。

## 方式 2：CMake 编译

> 推荐 MinGW-w64 + CMake 构建打包器与编辑器，无需手动维护编译命令。要求 CMake >= 3.16。

```bash
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build --target spk_packer -j
cmake --build build --target sprite_editor -j
```

---

# 精灵编辑器 sprite_editor.exe

可视化序列帧编辑器：手动调整每帧坐标（洋葱皮辅助）、全帧色盘换色（容差匹配），支持保存 PNG、打包 SPK、操作历史撤销/重做。技术栈：GLFW + OpenGL3 + ImGui + lodepng。

## 依赖（公共目录，不进项目）

| 依赖 | 默认路径 | 说明 |
|---|---|---|
| GLFW 3.4 | `E:/Code/utils/glfw-3.4.bin.WIN64` | 预编译库，含 `lib-mingw-w64/libglfw3dll.a`、`glfw3.dll` |
| Dear ImGui | `E:/Code/utils/imgui` | 源码 + `backends` |

两个路径都是 CMake 缓存变量，可覆盖：

```bash
cmake -S . -B build -DIMGUI_DIR=你的imgui路径 -DGLFW_DIR=你的glfw路径
```

## 编译

```bash
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build --target sprite_editor -j
# 产物：build/sprite_editor.exe（POST_BUILD 自动把 glfw3.dll 拷到 exe 旁）
```

## 界面与用法

- **画布**：整个窗口就是画布；原点 `(0,0)` = **角色脚下**（锚点位置），精灵左上角 = `(off_x-ref_x, off_y-ref_y)`。坐标轴/原点/精灵随缩放（10%~400%）整体缩放。
- **左边小窗**：加载目录、偏移开关、手动选 pos.txt、输出目录、SPK 文件名、打包/保存 PNG、操作历史。
- **右边小窗**：坐标（off_x/off_y、±1 微调、参考点 ref_x/ref_y 默认 232/328）+ 色盘换色。
- **底部小窗**：帧率、循环、上一帧/播放暂停/下一帧、帧号跳转、缩放、洋葱皮。

| 操作 | 说明 |
|---|---|
| 选择并加载目录 | 选含 `0.png~N.png` 的目录；目录记入 `sprite_editor.cfg`，下次启动自动加载；对话框默认定位上次目录 |
| 带偏移量 | 勾选=读/写 `pos.txt` 并保留 `off_x/off_y`；取消=不读 `pos.txt`，偏移落 0，保存 PNG 不生成 `pos.txt`，打包写无偏移条目 |
| 手动选择 pos.txt | 优先于目录内 `pos.txt`；选完对已加载目录即时重载 |
| SPK 文件名 | 输入打包文件名；未带 `.spk` 自动补后缀，带了就按输入的来 |
| 打包 | 从内存直接写 SPK，绕开 CLI 打包器内写死的通道替换；成功/失败在下方状态文字反馈（成功绿、失败红） |
| 保存 PNG | 写 `i.png`；仅带偏移模式生成 `pos.txt`（`\t` 分隔）；状态文字反馈 |
| 帧控制 | 帧率输入、循环勾选、上一帧 / 播放(暂停) / 下一帧、帧号跳转 |
| 平移画布 | 鼠标**中键**按住拖动，整体移动画布/原点 |
| 色盘换色 | 点色卡选源色 → 设目标色 → 调容差（RGB 欧氏距离 0~441）→ 预览当前帧 → 应用到全部帧（alpha 保留） |
| 撤销/重做 | `Ctrl+Z` 撤销 / `Ctrl+Shift+Z` 或 `Ctrl+Y` 重做，操作历史面板实时可见 |

> 坐标系口径：锚点 `(ref_x-off_x, ref_y-off_y)` 落在角色脚下（原点），故精灵左上角相对原点 = `(off_x-ref_x, off_y-ref_y)`。

## main.lua 偏移口径

- 读 SPK 头整包标志：`use_offset=1` 时按 `offX = 232 - off_x`、`offY = 328 - off_y` 换算；`use_offset=0` 时偏移兜底 `0,0`，锚点即左上角。
- 无偏移包跳过 `pos.txt` 对照，PNG 参考路偏移同样兜底 `0,0`，两侧口径一致。
