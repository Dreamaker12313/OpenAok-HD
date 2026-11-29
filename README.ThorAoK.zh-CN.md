# Thor AoK 中文版（本分支）

Thor AoK 是 [OpenAoK](https://github.com/Zaydme/openaok) 的 Android/双屏掌机移植，
用你自己的《帝国时代 II》文件运行，不附带任何游戏数据。

这个分支在原版基础上做了四件事：

1. **支持 2013 年的 HD 版目录**（`Data/*.drs` 布局）。国内常见的简体中文硬盘版
   就是这一版：文本在 `Bin/en/language*.dll` 里，随机地图和 AI 在
   `Data/gamedata.drs` 里，音乐在 `Sound/stream/` 里。
2. **汉化**：合并基础版、征服者、1.0c 补丁三个语言 DLL 的中文文本；把 DLL
   里的 Windows 字体名（宋体、楷体_GB2312、仿宋_GB2312）映射到播放器自带的
   中日韩字体；命令面板和启动器补上 `values-zh`；长段中文按字换行。
3. **征服者内容**：18 个文明全部可选，征服者的 8 张随机地图、它的 AI、
   4 个 `xcam` 战役、雪地/丛林地形、农田自动复种和村民建完回岗。
   完整说明见下面的“征服者”一节。
4. **可改造的触控**：手势、双屏命令面板、单屏界面都在源码里，入口见
   [触控修改指南](MODDING.zh-CN.md)。

## 快速开始

### 1. 生成数据包

在电脑上（Windows、macOS 或 Linux，需要 Python 3、CMake 和一个 C++ 编译器）：

```sh
python3 -m pip install fonttools          # 只在重新生成中文字体时需要
python3 android/package.py --hd "/path/to/Age2HD"
```

输出在 `android/build/OpenAoK-data/`。`--hd` 会自动认出两种 HD 目录：

| 目录特征 | 对应版本 |
|---|---|
| `Data/graphics.drs`、`Data/empires2_x1_p1.dat`、`Bin/en/language.dll` | 2013 原版 / 简体中文硬盘版 |
| `resources/_common/drs/`、`resources/en/strings/` | 后来的 HD 更新版 |

转换器会做这些事：

- 复制 `graphics.drs`、`interfac.drs`、`sounds.drs`、`terrain.drs`；
- 用征服者的 `gamedata_x1.drs` 作为 `gamedata.drs`（23 张随机地图 + 29 个 AI 文件）；
- 用 `blendomatic_x1.dat` 代替 1999 版的 `blendomatic.dat`；
- 复制 HD 字体、23 首文明/菜单音乐（改成 1999 版的曲名）；
- 复制 9 个战役（5 个国王时代 + 4 个征服者）的 `.cpn`/`.cpx`、过场图和中文旁白；
- 合并 `language.dll`、`language_x1.dll`、`language_x1_p1.dll` 的文本，
  写成 `assets/extracted_data/strings.json`；
- 把字体表里手机上没有的 Windows 字体名改成 `Arial`；
- 由 `tools/data/package_data.py` 放入 `tools/data/fonts/NotoSerifCJKsc-Subset.ttf`
  作为 `fonts/Arial.ttf`。没有粗体文件时，引擎会像 GDI 一样描粗。

数据包约 750 MB，含 5 个国王时代战役、4 个征服者战役（匈奴王阿提拉、熙德、
蒙特苏马、征服者的战役）和它们的中文旁白。HD 的 `Avi/AOEIIHD.wmv` 影片没有复制。

## 征服者

- **18 个文明**：13 个国王时代 + 西班牙、阿兹特克、玛雅、匈奴、高丽，科技树、
  单位、科技、中文名和文明主题曲都在。
- **23 张随机地图**：国王时代的 15 张 + 斯堪的纳维亚、蒙古、盐碱沼泽、尤卡坦、
  丛林竞技场、绿洲、幽灵湖、游牧民族。地图名和 AI 的 `<map-type>` 都认。
- **征服者 AI**：`gamedata_x1.drs` 的 60001–60029，村民/采集/渔船参数也按征服者
  的脚本重新提取。
- **地形**：雪地、雪地泥土、雪地草地、丛林、竹林、松林、雪林。
- **规则**：农田耗尽后，如果附近有磨坊且木材够，自动原地复种；村民建完房子、
  兵营等后回到原来的采集工作，而不是站在旁边发呆。
- **游戏模式**：奇迹竞赛（第一个建成奇迹即胜）、保护奇迹（每人开局一座奇迹，
  失去奇迹即出局）和占山为王（地图中央的纪念碑，附近只有一方军队时开始计时，
  守住 300 年获胜）都已接进胜利逻辑。
- **战役**：4 个 `xcam` 战役暂时放在 **单人游戏 → 定制战役** 里（战役书那页的
  5–8 号位布局在 HD 的 `interfac.drs` 里是空的，做进书里需要另画/另找布局）。
  名字和关卡名是中文的。
- **还没做的**：战役书 5–8 号位美术；部分征服者新单位的特殊行为（如有偏差，
  按具体单位报）。

### 2. 放到手机

把整个 `OpenAoK-data` 文件夹复制到手机的 `Download/`（或 SD 卡）：

```sh
adb push android/build/OpenAoK-data /sdcard/Download/
```

### 3. 在启动器里选择

打开 Thor AoK → **选择数据文件夹** → 进入 `Download/OpenAoK-data` →
**使用此文件夹** → **允许**。启动器按 `manifest.txt` 校验每个文件的 CRC
后复制到应用私有目录，之后直接点 **开始游戏**。

### 4. 构建 APK（需要时）

```sh
cd android && ./fetch_deps.sh && cd ..
thor/build.sh                  # → dist/ThorAoK.apk
thor/build.sh --install        # 顺便 adb install -r
```

需要 JDK 21、Android SDK platform 36、NDK 28.2、CMake 3.31.6。数据包与 APK
的 `DATA_VERSION` 必须一致；本分支没有改动 `STAMP_VERSION`，所以 0.3.0 的
APK 可以直接读这份数据包。

## 中文字体

- 数据包里的 `fonts/Arial.ttf` 是 Noto Serif CJK SC 的子集，覆盖
  `strings.json` 的全部字符、ASCII 和 GB 2312 一级常用字（3,755 个）。
- 要换字体（比如换成黑体），重新生成：

  ```sh
  OPENAOK_CJK_SOURCE=/path/to/NotoSansCJK-Regular.ttc \
      python3 tools/data/make_cjk_font.py
  ```

  脚本会从 TTC 里挑简体字面，按当前 `strings.json` 取字，再写回
  `tools/data/fonts/NotoSerifCJKsc-Subset.ttf`。
- 也可以跳过内置字体：`OPENAOK_FONT=/path/to/font.ttf python3 android/package.py --hd ...`。

## 已知限制

- 占山为王用中央的 `KOH-FLAG` 纪念碑和 8 格范围计时，是现有素材下的近似实现；
  原版的占领范围/计时细节可能略有不同。
- 随机地图、弑君、死亡竞赛、奇迹竞赛、占山为王、保护奇迹六种都可用。
- `xcam` 战役在“定制战役”里，不在战役书；战役书 5–8 号位的布局数据在 HD 的
  `interfac.drs` 里是空的。
- 征服者新单位的特殊行为还没有逐项核对；发现某个单位不对劲，报名字即可。
- 没有默认快捷键（HD 没有 1999 版的 `EMPIRES2.EXE`）；触屏和命令面板不受影响。
- 中文换行、18 文明、征服者规则都在 C++ 源码里，**必须重新编译 APK** 才生效；
  只换数据包时，APK 仍是 13 文明和旧的采集/农田逻辑。

## 许可

代码仍是 MIT；第三方组件见 `THIRD_PARTY_NOTICES.md`。游戏数据、文本、图像、
音乐属于微软，请只在自己的设备上使用。
