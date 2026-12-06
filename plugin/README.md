# LayerChange.aux2 — 在 AviUtl2 内部直接做层转换

把本仓库"外部改 .aup2 文件"的思路搬到 AviUtl2 内部：**选中多个对象 → 右键 → 合并到同一图层**，不需要再导出、解析、重新打开工程。

## 为什么可以做成插件

AviUtl2 的 SDK 已经提供了直接操作时间线所需的全部接口，所以**不再需要 aup2 解析器**（也就不存在正则匹配失败的风险）：

| 需要的功能 | SDK 接口 |
| --- | --- |
| 右键菜单挂载 | `register_object_menu(name, func)` |
| 取选中的对象 | `EDIT_SECTION::get_selected_object(i)` / `get_selected_object_num()` |
| 取对象的层与帧 | `EDIT_SECTION::get_object_layer_frame(h)` → `{layer, start, end}` |
| 移动对象 | `EDIT_SECTION::move_object(h, layer, frame)` |
| 撤销 | 在一个 `EDIT_HANDLE::call_edit_section()` 回调里做的所有修改会**自动合并成一次 Undo** |

插件类型是**通用插件 `.aux2`**（`RegisterPlugin(HOST_APP_TABLE*)`），不是 `anm2` 脚本 —— Lua 脚本只能做滤镜/对象效果，碰不到时间线编辑。

## 使用

1. 在图层编辑区选中多个对象（Ctrl / Shift / 框选）。
2. 右键 → **选择オブジェクトを同一レイヤーに統合...**（中文界面：将选中对象合并到同一图层...）
3. 在弹窗里确认：
   - **目标图层**（默认 = 选中对象中最靠上的那一层）
   - **起始帧**（打包模式的起点）
   - **排列方式**
     - 紧凑排列：按"原起始帧 → 原图层"排序，从起始帧开始无缝隙依次排下去（对应原工具的帧范围调整）
     - 保持原位置：只换层，不动帧；目标位置被占就跳过

## 排列算法

```
1. 收集选中对象 {handle, layer, start, end}，按 (start, layer) 稳定排序
2. 扫描目标图层上"非选中"对象的占用区间，得到 occ[]
3. 每个对象按顺序求第一个不冲突的落点 pos：
      pos >= cursor 且 [pos, pos+len) 与 occ 无交集
   成功则写回 occ 并把 cursor 推到 pos+len
4. 执行 move_object；失败的重试若干轮（前一个对象挪走后才空出来的位置）
5. 目标位置与现状相同的直接跳过，最后按成功/跳过数量回报
```

`move_object` 在目标位置有对象时会失败，这也是第 4 步需要重试的原因——多个选中对象互相"占着对方要去的格子"时，靠多轮重试自然解开。

## 编译 / 安装

需要 VS2022（MSVC）+ CMake。双击 `build.bat` 即可，它会编译并自动复制到 `%ProgramData%\aviutl2\Plugin\`。

手动：

```bash
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
# 产物: build/Release/LayerChange.aux2
```

命令行版本（不复制到插件目录）：

```bash
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 && cmake --build build --config Release
copy build\Release\LayerChange.aux2 "%ProgramData%\aviutl2\Plugin\"
copy Language\*.aul2 "%ProgramData%\aviutl2\Language\"
```

装好后重启 AviUtl2。卸载就是删掉 `Plugin\LayerChange.aux2` 和 `Language` 下的三个 `.aul2`。

## 界面语言

日文内置在 `src/LayerChange.rc` 与 `src/LayerChange.cpp` 的字符串里（默认值），其他语言靠 `.aul2` 覆盖：

```
Language/<语言代码>.LayerChange.aul2        ; 例: zh / English / Default
        [LayerChange.aux2]                  ; 节名必须是插件文件名
        日文原文=译文
```

- 右侧译文里的 `%d` 顺序必须和日文原文一致（`swprintf_s` 不支持 `%2$d` 这种位置参数）
- `Default.LayerChange.aul2` 就是完整 key 列表，加新语言照抄一份改名即可
- 改完 `cpp` 后可以用脚本核对 key 有没有漏：所有 `tr(L"...")` 的字面量都必须在 `.aul2` 里出现

## 目录

```
plugin/
├── sdk/                    # AviUtl2 SDK 头文件 (plugin2.h / config2.h / logger2.h)
├── src/LayerChange.cpp     # 主体
├── src/LayerChange.rc      # 设置对话框
├── src/resource.h
├── Language/               # Default(日文, 即 key 列表) / English / zh 语言文件
├── CMakeLists.txt
└── build.bat               # 一键编译 + 安装
```

## 待办

- 支持跨场景（现在只处理当前场景的选中对象，多场景本来就互不影响）
- 可选"反向顺序 / 从下往上"的打包方向
- 记住上次的目标图层与模式
