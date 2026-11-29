# OpenAokHD 1.7

**《帝国时代 II：HD 版》的 Android 原生移植，使用你自己的 HD 游戏数据运行。**

本项目基于 [OpenAoK](https://github.com/Zaydme/openaok) 引擎，针对 Android 触控和 16:9 / 18:9 手机屏幕重做了界面与操作。

![OpenAokHD 1.7 游戏界面](screenshots/hud-1080.jpg)

## 1.7 新界面

### DE 风格分离式 HUD

- 深色玻璃材质，资源顶栏、选中面板、命令区、编队区各自独立。
- 1080p 下整体按 864 基准等比缩放，不再只放大背景、文字和图标仍偏小。
- 命令区 5×3 正方形格填满右侧面板。
- 编队区位于选中面板与命令区之间，两行 4×2 贴底。
- 小地图按钮在小地图井和选中面板之间居中。
- 864 / 768 / 600 / 1080 都保持同一布局与完整功能。
- 所有绘制区与点击区使用同一套缩放坐标。

### HD 主菜单

- 保留 HD 版主菜单的木屋、旗帜、盾牌和羊皮纸视觉。
- 单人游戏、游戏教程、历史、多人游戏、地图编辑器、选项、MOD 管理器、退出。
- 中文标题和说明按 800×600 逻辑分辨率布局，适配不同窗口宽度。

![HD 主菜单](screenshots/hd-main-menu.jpg)

## 功能

- HD 版 `Data/*.drs` 数据读取：图形、界面、音效、地形、语言。
- HD 官方 AI：
  - `gamedata.drs` 标准 AI；
  - 场景内嵌 `.per`；
  - DLC 战役 AI 编译与执行；
  - 场景 AI 无有效规则时回退标准 AI。
- 战役与 DLC 战役：
  - 场景触发器、目标、外交、AI Script Goal；
  - DLC 场景说明与草图插画；
  - 修复进战役闪退、退回主菜单卡死。
- 触控操作：
  - 点选、框选、长按；
  - 编队 Shift 增删；
  - 命令格、编队、顶栏、小地图、选中分页完整命中。
- 中文界面与游戏内文本，按字换行。

## 构建

需要 Android SDK、NDK 28、JDK 21、CMake。

```sh
cd android
./gradlew assembleRelease
```

首次运行需要导入你自己购买的《帝国时代 II：HD 版》数据：

```sh
python3 android/package.py --hd "<Steam>/steamapps/common/Age2HD"
```

把生成的 `OpenAoK-data` 放到手机存储，在应用中选择该目录并授权。仓库不包含任何游戏数据。

桌面端仍可按上游 OpenAoK 的方式构建：

```sh
./build.sh
cd build && ./OpenAoK
```

## 目录

```text
src/           引擎与界面源码
src/ai/        AI 脚本解析与运行时
src/ecs/       模拟、触发器、单位与建筑
src/rendering/ HUD、世界渲染
src/screens/   主菜单、战役、选项
tools/         数据转换与检查工具
docs/          文档与 1.7 更新说明
android/       Android 工程与打包脚本
third_party/   第三方源码
```

## 版本

- 版本名：`1.7`
- 版本号：`381`
- 发布包：`OpenAokHD-1.7.apk`
- 更新说明：[CHANGELOG-1.7.md](CHANGELOG-1.7.md)

## 许可

代码遵循仓库中的 `LICENSE`。游戏数据、图形、声音和文本版权归 Microsoft / Xbox Game Studios 所有，本项目不分发游戏数据。

本项目与 Microsoft、Xbox Game Studios 无关联。
