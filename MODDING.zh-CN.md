# 触控修改指南

这份代码里有两套触控，改之前先分清：

| 层 | 管什么 | 主要文件 |
|---|---|---|
| 引擎触控 | 地图上的点按、长按、拖动、双指平移、捏合缩放；建筑放置 | `src/hal/Touch.cpp`、`src/hal/Pointer.cpp` |
| 命令面板 | 第二块屏上的资源栏、小地图、选中单位、命令格子、前往页、游戏页 | `android/app/src/main/java/org/openaok/game/ThorDeck.java` |

命令面板的数据和命令通过 JNI 走 `ThorBridge.java` → `src/thor/Thor.cpp`：
引擎每帧写一份快照，面板只读快照；面板的点按发回命令，引擎在自己的线程里
调用和原版面板按钮相同的代码。

## 1. 引擎触控

`src/hal/Touch.cpp` 里的状态机：

- `kHoldMs = 300`：手指停多久算长按（右键）。
- `kSlop = 0.02f`：手指允许抖动的范围，按屏幕高度算；超过就变成拖动。
- `Mode`：`Idle`、`Pending`、`Dragging`、`Held`、`Aiming`、`Panning`。
- `Down` / `Motion` / `Up`：单指点击、拖动、长按；第二根手指按下进入 `Panning`。
- `TakePan` / `TakeZoom`：把两指平移和捏合交给渲染器。
- `Handle(const SDL_Event&)`：SDL 事件的入口。

常见改法：

- 觉得长按右键太灵敏：把 `kHoldMs` 调到 400–500。
- 觉得拖动容易误触：把 `kSlop` 调大（0.03–0.05）。
- 想加双击选择同类：在 `Up` 里记录上一次点击的时间和位置，和 `DoubleClick`
  的现有处理合并（`src/core/InputManager` 里有双击逻辑可以复用）。
- 想改双指方向：改 `TakePan` 里的 `pan_dx/pan_dy`，注意别把符号弄反。

改完需要重新编译 `libmain.so`（见文末）。

## 2. 命令面板

`ThorDeck.java` 是一块 1240×1080 的逻辑画布，按 `s = min(w/W, h/H)` 缩放，
所有布局都是这个坐标系里的 `RectF`：

- `header`、`mapPanel`、`selPanel`、`buttons`、`groups`、`small`、`tabs`、
  `grid`、`tiles`、`queueRects`：改位置/大小就改这些。
- `onDraw` 负责画；`onTouchEvent` 只做命中测试和发命令。
- 长按由 `poll` 里的 `HOLD_MS = 420` 判定；按住命令格显示帮助，按住编组
  按钮保存编组。
- 删除是两段式：第一次点只在 `deleteArmedUntil` 里记 3 秒，第二次才发
  `CMD_DELETE`。
- 小地图拖动把 0..1 的坐标用 `CMD_MINIMAP` 发给引擎。
- 所有可见文字都来自 `res/values/strings.xml`（中文在 `values-zh/`）；
  格子里的单位名、帮助文字来自游戏文本（`ThorBridge.text`）。

常见改法：

- 加一个按钮：在 `onDraw` 里画、在 `onTouchEvent` 的 `ACTION_DOWN` 里命中、
  在 `ACTION_UP` 里发 `ThorBridge.push(...)`；新命令要在 `ThorBridge` 和
  `Thor.cpp` 的 `Command` 枚举里各加一个。
- 改格子数量：`tiles` 现在是 15 个，`Thor.cpp` 的 `kCommandInts` 和快照布局
  跟着改。
- 调字号：`label(...)` 的最后一个数字是像素大小，按 1240×1080 逻辑坐标。

## 3. 单屏手机

现在的逻辑：

- `ThorScreens.hasSecondScreen()` 找不到第二块屏时，`GameActivity` 不启用
  双屏模式，引擎保留原版顶栏/底栏，单屏直接触控原版界面。
- 只有找到第二块屏，才把 `ThorDeck` 放进 `Presentation`，同时
  `setDualScreen(true)` 让引擎把原版界面藏起来。

想在单屏手机上用命令面板，需要自己做一层：

1. 在 `GameActivity` 里不要只判断 `hasSecondScreen()`，而是一个开关
   （设置项或 `Intent` extra）。
2. 把 `ThorDeck` 作为普通 `View` 叠在 SDL 的 `SurfaceView` 上方，放在屏幕
   下方（例如占 38% 高度），并让它获得触摸；地图区域仍交给 SDL。
3. 同时调用 `ThorBridge.setDualScreen(true)`，否则引擎会画原版底栏，和面板
   重叠。
4. 注意 `Presentation` 版本会自己处理 `onResume/onPause`；叠层版本要在
   `GameActivity` 的生命周期里调用 `deck.start()/stop()`。
5. SDL 的画面不会被自动缩小。要么让面板半透明盖住底部，要么用
   `SDL_SetWindowSize`/`SurfaceView` 的 `setFixedSize` 把画面缩到上半屏
   （`ThorScreens` 里已经按目标屏尺寸创建 `Presentation`，可参考）。

这部分没有现成实现，改完建议先在 `ThorDeck` 里加日志确认命中坐标，再上真机。

## 4. 汉化相关

- 游戏文本：`assets/extracted_data/strings.json`，键是 LANGUAGE.DLL 的字符串
  id。2013 中文版由 `tools/data/convert_hd2013.py` 从
  `Bin/en/language*.dll` 合并生成。
- 字体表：字符串 id 110–211 是 34 个字体项（字体名、字号、样式）。转换器把
  手机上没有的 Windows 字体名改成 `Arial`，数据包再把
  `fonts/Arial.ttf` 换成内置的 Noto Serif CJK 子集。
- 兜底：`src/rendering/Text.cpp` 的 `KnownFamily()` 会把不认识的字体名也送到
  Arial；`Wrap()` 在单词太长时按字符断开，中文长句才不会冲出屏幕。
- 启动器/面板：`android/app/src/main/res/values-zh/strings.xml`。

换字体后要重新打包数据；改换行或字体兜底后要重新编译 APK。

## 5. 编译与调试

```sh
# 桌面（最快验证数据/文字）
./build.sh
cd build && ./OpenAoK

# Android
cd android && ./fetch_deps.sh && cd ..
thor/build.sh
thor/build.sh --install
```

- 日志：`adb logcat -s OpenAoK SDL`；引擎把 `[Text] N of 34 fonts open`、
  `[HAL] ... archive` 打在 logcat 里。
- 截图：桌面版 `./OpenAoK --screenshot out.bmp --game`。
- 数据检查：`python3 android/package.py --hd <Age2HD>` 会打印每个提取器的结果；
  数据包里的 `manifest.txt` 可以直接用 `zlib.crc32` 复核。
