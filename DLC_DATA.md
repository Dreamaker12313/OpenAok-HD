# DLC 战役数据说明

本源码包只包含 DLC 的代码和转换工具，不包含 DLC 的游戏素材。
DLC 素材属于《帝国时代 II HD》的游戏数据，需要单独取得并导入。

## 代码位置

- `src/screens/Campaigns.cpp`：`PrepareDlc()`、`DlcCampaign` 页面
- `src/screens/Screens.h`：`Id::DlcCampaign`
- `src/scenario/Campaign.cpp`：战役 `.cpx` 读取
- `tools/data/convert_dlc_campaigns.py`：把 HD 的 DLC 战役转换为本引擎格式
- `assets/extracted_data/campaign_menu/`：DLC 战役封面（若已生成）

## 运行时需要的目录

游戏从数据包读取：

```text
<sdcard>/Download/OpenAoK-data/
  assets/original/CampaignDlc/
  assets/original/CampaignDlc/en/*.mp3
  assets/extracted_data/campaign_menu/
  assets/extracted_data/dlc_campaigns.json
```

其中的 `CampaignDlc` 必须包含 HD 版的 DLC 战役资源，例如：

```text
CampaignDlc/backgrounds/
CampaignDlc/en/
CampaignDlc/forgotten/
CampaignDlc/african/
CampaignDlc/rajas/
```

## 首次使用

1. 安装 APK。
2. 准备完整的 `OpenAoK-data` 数据包，并确认包含上面的 `CampaignDlc`。
3. 启动游戏，让 `CopyActivity` 把数据包导入到应用私有目录。
4. 进入“单人游戏 → 失落帝国 / 非洲王国 / 王者崛起”即可看到 DLC 战役。

## 从 HD 原版数据转换

```bash
python3 tools/data/convert_dlc_campaigns.py <HD 游戏目录> <OpenAoK-data 目录>
```

转换完成后确认生成：

```text
assets/original/CampaignDlc/
assets/extracted_data/dlc_campaigns.json
```

## 常见问题

- 只安装 APK、不导入数据包：DLC 入口为空或无法进入。
- 数据包里没有 `CampaignDlc`：只包含原版战役，DLC 列表查不到。
- 源码编译产物不包含游戏数据：这是正常设计，避免把受版权保护的游戏资源放进源码仓库。
