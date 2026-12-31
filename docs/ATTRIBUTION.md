# 数据、素材来源与许可声明

本项目是《魔塔50层》经典玩法的非官方学习/怀旧复刻，与任何原作发行方无隶属或背书关系。

## 上游数据与像素素材

- **地图、怪物/道具/NPC/事件数值与台词、经典像素图块（155 张 PNG）**
  来自 MIT 许可的开源项目 [`yunny0/magic-tower-50-remaster`](https://github.com/yunny0/magic-tower-50-remaster)
  （Godot 4 重构的经典 50 层魔塔，覆盖 0F–50F 共 51 层）。
  - 该项目的 `data/*.json`（`floors.json`、`monster.json`、`prop.json`、`npc.json`、`event.json`、`rules.json`、`door.json`、`global.json`）经本工程 `firmware/tools/export_data.py` 预处理后导出为 `firmware/magic_tower/src/gen_data.cpp`。
  - 该项目的 `assets/classic/*.png` 经本工程 `firmware/tools/gen_sprites.py` 缩放为 RGB565 图集 `gen_sprites.cpp`。
  - 许可文件副本：`firmware/tools/source_data/LICENSE_yunny0_remaster.txt`（MIT License）。
- **上述项目的上游素材声明**（引自其 README）：
  - 地图/数据库、155 张经典 PNG 与 7 个音效来自 MIT 许可的 [`tacthgin/MagicTower`](https://github.com/tacthgin/MagicTower)，原作者版权声明为 “Copyright (c) 2021 陈起慧”。
  - h5mota.com 50 层魔塔用于生成与交叉核验静态地图基准、暗墙与事件语义（本项目未使用该站美术或音频）。
- **点阵字库**：`firmware/tools/gen_font.py` 使用本机 Windows 宋体（SimSun）16px 渲染，仅包含游戏/界面所需的 881 个字形；字体本身版权归原作者/字体厂商所有，点阵位图仅随固件用于文本显示。如需公开发布，请确认字体授权或替换为开源点阵字体后重新运行 `gen_font.py`。

## 本项目原创内容

- `firmware/magic_tower/src/game_core.*`：可移植 C++17 游戏引擎（规则、事件解释器、存读档），依据上游行为规格重新实现。
- `firmware/magic_tower/src/st7789.*`、`input.*`、`app.*`、`magic_tower.ino`：ESP32-S3 硬件驱动、界面与主程序。
- `firmware/tools/*.py`：数据导出、图集与字库生成脚本。
- `firmware/tests/*`：本机单元测试、UI 仿真器。
- `hardware/*`：接线表、原理图、PCB 布局布线、Gerber、KiCad 工程、BOM（脚本化 EDA 流程生成）。

## 许可

本项目原创代码与硬件设计采用 MIT License。再分发时请保留本声明与上游 MIT 许可文件。
