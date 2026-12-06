# aviutl2_layerchange

AviUtl2 图层合并插件（`.aux2`）：**选中多个对象 → 右键 → 合并到同一图层**，全程在 AviUtl2 内完成，不碰工程文件。

![LayerChange](docs/img1.png)

## 解决什么问题

一次性导入多个媒体文件时，AviUtl2 会把它们放在各自的图层里，做线性编辑就得一个个拖。这个插件让你多选之后右键一次性收拢到目标图层，可选按顺序无缝排列。

和"外部改 `.aup2`"的做法相比，插件直接操作时间线：不用导出、不用解析、不用重新打开工程，也不存在解析失败的风险。

## 功能

- **右键菜单**：图层编辑区选中对象后右键 →「选择オブジェクトを同一レイヤーに統合...」
- **紧凑排列**：按「原起始帧 → 原图层」排序，从指定起始帧开始无缝排下去（相当于帧范围调整）
- **保持原位置**：只换图层不动帧，目标位置被占用就跳过并回报数量
- **一次 Undo**：整批移动合并为一步撤销
- **三语界面**：日文（内置）/ 英文 / 中文，跟随 AviUtl2 的界面语言

## 安装

需要 AviUtl2 2.x（开发环境为 2.1.20）。

**方式一：拖入安装（推荐）**

1. 从 Releases 下载 `LayerChange.au2pkg.zip`
2. 直接拖到 AviUtl2 的预览画面上
3. 按提示确认，重启 AviUtl2

装好后文件落在 `Plugin\LayerChange\LayerChange.aux2` 和 `Language\*.aul2`，卸载在 AviUtl2 的包管理里删掉即可，不写注册表、不改配置。

**方式二：手动复制**

```
LayerChange.aux2      → %ProgramData%\aviutl2\Plugin\LayerChange\
Language\*.aul2       → %ProgramData%\aviutl2\Language\
```

> 两种方式别同时用，`Plugin\` 下留一份就够，重复会加载两次。

## 编译

需要 VS2022（MSVC）+ CMake。双击 `build.bat` 会自动编译并安装到插件目录。

手动：

```bash
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
# 产物: build/Release/LayerChange.aux2
```

静态链接 CRT，不依赖 VC++ 运行库。

## 打包发布

`package.bat` 生成 `dist/LayerChange.au2pkg.zip`，结构就是 AviUtl2 的包格式（拖进预览画面即可安装）：

```
LayerChange.au2pkg.zip
├── Plugin/LayerChange/LayerChange.aux2
├── Language/Default.LayerChange.aul2
├── Language/English.LayerChange.aul2
├── Language/zh.LayerChange.aul2
├── package.ini
└── package.txt
```

- `package.ini` 的 `[package]` 段定义 `id` / `name` / `information` / `file` / `uninstallSubFolderFile`
- 只有 `Plugin/` `Script/` `Language/` `Alias/` `Figure/` `Transition/` `Preset/` `Default/` 这些目录下的文件会被安装，其他位置会被忽略
- `package.txt` 的内容会在安装对话框里显示
- 包里的路径分隔符用 `/`，安装器自己会转成 `\` 记进 `%ProgramData%\aviutl2\Package\<id>.ini`

## 实现说明

插件类型是**通用插件 `.aux2`**（`RegisterPlugin(HOST_APP_TABLE*)`）。Lua 脚本（`anm2`/`obj2` 那一套）只能做滤镜和对象效果，碰不到时间线编辑，所以只能走 C++。

| 需要的功能 | SDK 接口 |
| --- | --- |
| 挂右键菜单 | `register_object_menu(name, func)` |
| 取选中对象 | `EDIT_SECTION::get_selected_object(i)` / `get_selected_object_num()` |
| 取对象的层与帧 | `EDIT_SECTION::get_object_layer_frame(h)` → `{layer, start, end}` |
| 移动对象 | `EDIT_SECTION::move_object(h, layer, frame)` |
| 撤销 | `EDIT_HANDLE::call_edit_section()` 回调内的修改自动合成一次 Undo |

排列算法：

```
1. 收集选中对象 {handle, layer, start, end}，按 (start, layer) 稳定排序
2. 扫描目标图层上"非选中"对象的占用区间，得到 occ[]
3. 逐个求第一个不冲突的落点 pos：pos >= 起始帧，且 [pos, pos+len) 与 occ 无交集
   成功则把该区间写回 occ，并把游标推进到 pos+len
4. 执行 move_object；失败的重试若干轮
5. 目标位置与现状相同的直接跳过，最后回报成功 / 跳过数量
```

第 4 步的重试是必要的：`move_object` 在目标位置有对象时会失败，而多个选中对象可能互相占着对方要去的格子，只能靠"前一个挪走 → 下一轮再进"逐步解开。

菜单回调里不直接改数据，而是把请求 `PostMessage` 到自己的隐藏窗口，在编辑锁之外弹对话框、再调用 `call_edit_section`，避免在持锁期间跑模态循环。

## 界面语言

日文是内置默认值（`src/LayerChange.rc` 与 `src/LayerChange.cpp`），其他语言用 `.aul2` 覆盖：

```
Language/<语言代码>.LayerChange.aul2     ; 例: zh / English / Default
        [LayerChange.aux2]               ; 节名必须是插件文件名
        日文原文=译文
```

- 译文里的 `%d` 顺序必须和日文原文一致（`swprintf_s` 不支持 `%2$d` 这类位置参数）
- `Default.LayerChange.aul2` 就是完整 key 列表，加新语言照抄改名即可
- 改完 cpp 要核对 key：所有 `tr(L"...")` 的字面量都必须在 `.aul2` 里出现，否则那一行会静默回退成日文

## 目录

```
├── src/                    # LayerChange.cpp / LayerChange.rc / resource.h
├── sdk/                    # AviUtl2 SDK 头文件 (plugin2.h / config2.h / logger2.h)
├── Language/               # Default(日文 key 列表) / English / zh
├── package/                # 发布包模板 (package.ini / package.txt)
├── CMakeLists.txt
├── build.bat               # 一键编译 + 就地安装
└── package.bat             # 一键生成 dist/LayerChange.au2pkg.zip
```

## 许可

MIT。SDK 头文件版权归 AviUtl ExEdit2 作者 ＫＥＮくん 所有。

> 早先的 Python GUI 版（外部解析 `.aup2`）已从主分支移除，需要的话见标签 `python-gui`。
