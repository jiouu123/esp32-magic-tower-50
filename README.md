# 魔塔50层 · ESP32-S3-N16R8 掌机（固件 + 硬件连接表 + PCB）

在 **ESP32-S3-N16R8**（16MB Flash + 8MB OPI PSRAM）与 **2.4 寸 ST7789 240×320 SPI 彩屏** 上完整部署经典《魔塔50层》全部内容：0F–50F 共 51 层、34 种怪物、32 种道具、39 类 NPC、27 段剧情事件、暗墙/机关/魔法伤害/商店/存读档/怪物手册/飞行传送等。屏幕与 ESP32 直接插在自制母座 PCB 上，7 个实体按键操作。

| 实机界面（固件真实渲染帧） | | |
|---|---|---|
| ![标题](docs/screenshots/01_title.png) | ![地图](docs/screenshots/02_map_floor1.png) | ![对话](docs/screenshots/03_dialog_npc.png) |
| ![怪物手册](docs/screenshots/04_monster_book.png) | ![商店](docs/screenshots/05_shop.png) | ![飞行](docs/screenshots/06_fly.png) |
| ![剧情](docs/screenshots/07_event_story.png) | ![道具](docs/screenshots/08_items.png) | ![通关](docs/screenshots/10_victory.png) |

> 截图由主机端 UI 仿真器驱动**与固件相同的 `app.cpp` 界面代码**渲染得到（见 `firmware/tests/ui_sim.cpp`），不是手绘效果图。

## 目录结构

```
ai测试/
├─ README.md                       本文件
├─ docs/
│  ├─ screenshots/                 固件界面截图（由 UI 仿真器生成）
│  └─ ATTRIBUTION.md               数据/素材来源与许可声明
├─ hardware/
│  ├─ 硬件连接表.md                ★ 完整接线表（屏幕/按键/电源/引脚选择依据）
│  └─ pcb/                         ★ PCB 设计工程（嘉立创 EDA 专业版）
│     ├─ PCB设计说明.md
│     ├─ schematic.png / preview_pcb.png / preview_top.png
│     ├─ _logs/                    EDA 流程日志、网表与焊盘/走线复核数据
│     └─ 魔塔50层掌机V2/           嘉立创 EDA 工程（.eprj3 + sch/ + pcb/）
└─ firmware/
   ├─ build/                       已编译好的固件（.bin / .bootloader.bin / .partitions.bin / .elf）
   ├─ magic_tower/                 Arduino 工程（ESP32 Arduino Core 3.3.x）
   │  ├─ magic_tower.ino
   │  ├─ src/config.h              引脚与显示参数（与接线表/PCB 一致）
   │  ├─ src/st7789.*              ST7789 SPI2 + DMA 整帧刷新驱动
   │  ├─ src/input.*               7 键扫描、消抖、方向键连发
   │  ├─ src/game_core.*           可移植游戏引擎（全部规则/事件/存读档）
   │  ├─ src/app.*                 界面/菜单/对话框/选项框/LittleFS 存档
   │  ├─ src/game_data.h           数据结构定义
   │  └─ src/gen_*.cpp             由工具生成的数据表（地图/文本/精灵/字库）
   ├─ tools/                       数据与资源生成脚本
   │  ├─ export_data.py            51 层地图/怪物/道具/NPC/事件 → gen_data.cpp
   │  ├─ gen_sprites.py            155 张经典图块 → 20×20/60×60 RGB565 图集
   │  ├─ gen_font.py               SimSun 16px → 16×16/8×16 点阵字库（881 字，无缺字）
   │  ├─ source_data/              上游 JSON 数据（含许可文件）
   │  └─ assets/classic/           155 张经典像素 PNG
   └─ tests/
      ├─ test_engine.cpp           本机单元测试（324 项断言）
      ├─ ui_sim.cpp + host_stubs/  主机端 UI 仿真器（导出真实界面帧）
      ├─ dumpfloor.cpp / mapdump.cpp  调试辅助
```

## 一、固件功能（经典魔塔50层）

- **完整 51 层**：0F–50F，11×11 格子，每层数据由上游经典数据预处理导出（暗格、暗墙通道、机关门、大怪物 3×3 占位、楼梯层差与落点等均按原逻辑烘焙）。
- **战斗系统**：攻击−防御破防判定、回合伤害、先攻、十字架（对兽人/兽人武士/吸血鬼攻击×2）、屠龙匕（对魔龙×2）、巫师/魔法警卫相邻固定伤害、魔法警卫夹击生命减半、神圣盾魔法免疫、40F+ 地图魔法与踏入致死保护。
- **怪物 34 种**（含史莱姆/蝙蝠/骷髅/法师/兽人/石头人/骑士/巫师/魔龙/魔王等），带弱化事件覆盖、击败触发事件与 Boss 首攻规则。
- **道具 32 种**：三色钥匙、红蓝血瓶/宝石（按楼层 1–5 倍成长）、各级剑盾、怪物手册（预测本层怪物伤害）、飞行魔杖（楼梯旁跨层传送，禁 44/50 层）、镐、地震卷轴、冰冻魔法、炸弹、魔法钥匙、圣水（`round(0.74×(攻+防))×10`）、幸运金币（金币×2）、十字架、屠龙匕、上下楼飞行器、中心飞行器（限 3 次）。
- **NPC 39 类**：小偷（两段剧情、打通暗道/移动）、老人、商人（金币交易、3% 祝福、圣水/手册/地震卷轴/回血等，有限/无限交易）、公主等。
- **27 段剧情脚本事件**：开场魔王洗点跳转、10F 骷髅队长、15F 吸血鬼、17F/40F 团战、魔王卫队/变身、23F 白墙机关（43 面墙全部触碰解锁 29F 事件）、39F 消失门、41F 墙门机关等，通用事件解释器（出现/消失/移动/对话/战斗/弱化/跳转/场景切换/机关门组）。
- **商店**：4/12/32/46 层能力祭坛，价格 `20+10n(n+1)`，生命 +100(n+1)、攻击 +2×系数、防御 +4×系数。
- **界面**：标题（有存档时 A 继续/B 新游戏）、状态栏（楼层/步数/生命/攻击/防御/金币/三色钥匙）、地图预计伤害角标（可开关）、底部消息条、分页对话框、可滚动选项框、主菜单（含测试用“调试”菜单：加三色钥匙/生命/攻击/防御/金币）、道具列表（描述+使用）、怪物手册、通关统计、死亡保护。
- **存档**：LittleFS 双备份（`.tmp` 回读校验 → 旧存档转 `.bak` → 替换 + CRC32），支持掉电/损坏恢复；存档大小约 20–40KB。

### 操作键位

| 按键 | 地图 | 菜单/列表 | 对话框 | 选项框 |
|---|---|---|---|---|
| 上/下/左/右 | 移动（长按连发） | 选择 | — | 选择（支持滚动） |
| A | — | 确认/使用 | 下一页/关闭 | 确认 |
| B | 打开菜单 | 返回 | 下一页/关闭 | 取消（拒绝/离开） |
| MENU | 打开菜单 | — | 下一页/关闭 | — |

菜单项：道具 / 怪物手册 / 存档 / 读档 / 显示伤害:开/关 / 调试 / 返回。

## 二、编译与烧录

已编译产物在 `firmware/build/`：

| 文件 | 大小 | 烧录地址 |
|---|---|---|
| `magic_tower.ino.bootloader.bin` | 20 KB | `0x0` |
| `magic_tower.ino.partitions.bin` | 3 KB | `0x8000` |
| `magic_tower.ino.bin` | 688 KB | `0x10000` |

**esptool 一键烧录**（ESP32-S3，16MB Flash）：

```bash
esptool --chip esp32s3 -p COMx -b 460800 write_flash --flash_mode dio --flash_size 16MB \
  0x0     firmware/build/magic_tower.ino.bootloader.bin \
  0x8000  firmware/build/magic_tower.ino.partitions.bin \
  0x10000 firmware/build/magic_tower.ino.bin
```

**Arduino CLI 编译/上传**（本工程实际使用的配置）：

```bash
arduino-cli compile --fqbn "esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,PartitionScheme=huge_app" firmware/magic_tower
arduino-cli upload  -p COMx --fqbn "esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,PartitionScheme=huge_app" firmware/magic_tower
```

实测编译占用（本次修复后用 ESP32 Arduino Core 3.2.1-cn 重新编译）：**Flash 689,198 字节（21%）**，全局变量 34,952 字节，剩余 292,728 字节内部 RAM（帧缓冲 153,600 字节从内部 DMA 内存分配，51 层运行态约 0.7MB 从 OPI PSRAM 分配）。
> 注意：构建路径不要包含中文（xtensa 链接器在非 ASCII 路径下会报无法打开输出文件），`arduino-cli --build-path` 请用纯英文目录。

### 数据/字库/图集重新生成

```bash
cd firmware/tools
python export_data.py     # JSON → magic_tower/src/gen_data.cpp
python gen_sprites.py     # PNG → gen_sprites.cpp/.h（32×32→20×20，96×96→60×60，字节序已交换）
python gen_font.py        # SimSun 16px → gen_font.cpp/.h（自动扫描源码与数据中的全部字符）
```

## 三、验证情况

| 验证项 | 结果 |
|---|---|
| 引擎本机单元测试（`firmware/tests/test_engine.cpp`，g++ 编译） | **324 项断言全部通过**：公式、1F→2F→3F 完整实走（拾取/开门/战斗/楼梯/事件1 三页对话+洗点跳转/小偷两段剧情+破墙/换层）、商店、NPC 交易、全部主动道具、地图魔法（含 40F+ 战斗场伤结算）与魔王通关、23F 白墙机关、39F 消失门（含魔法钥匙结算）、41F 墙门、飞行魔杖/飞行器、存读档往返/CRC 校验/跨重启计时与损坏拒绝 |
| 固件编译（本次验证用 ESP32 Arduino Core 3.2.1-cn；原作者原构建为 3.3.6-cn；esp32s3 16M+opi PSRAM+huge_app） | 通过，生成 bin/bootloader/partitions/elf（Flash 689,198 字节 / 21%，全局变量 34,952 字节） |
| 真实界面代码 UI 仿真（`ui_sim.cpp` 驱动 `app.cpp`） | 7 个场景 / 69 帧：标题、新游戏、拾取提示、菜单、道具列表、2F 读档、NPC 对话、怪物手册、4F 商店买入、飞行选项、3F 事件三页对话、事件后洗点传送、通关界面、调试菜单（加钥匙/生命/攻击/防御/金币） —— 人工检查布局无重叠/截断 |
| PCB 设计与 DRC（嘉立创 EDA 专业版工程，`hardware/pcb/魔塔50层掌机V2/`） | 33 器件 / 126 焊盘 / 17 网络；原理图 DRC 与 PCB DRC 均 **0 违规**，自动布线完成（307 段走线、28 过孔，线宽 0.254mm） |
| Gerber / BOM / 坐标生产文件 | 未随仓库导出；打样前在嘉立创 EDA 打开 `.eprj3` 工程自行导出 Gerber 与钻孔文件 |

> 说明：受当前环境限制（无实体开发板），未进行实机点亮验证；固件已通过编译与逻辑/界面级验证。PCB 为嘉立创 EDA 工程（不是 KiCad），已通过该工具内的 DRC 与自动布线验证，投板前可按 `hardware/pcb/PCB设计说明.md` 做一次人工复核。

## 四、硬件与 PCB

> PCB V2.0：**90×92mm**（满足**嘉立创 2 层免费打样 ≤100×100mm** 条件）；**电阻 R1–R12、电容 C1–C11 全部为 0805 贴片封装（SMD）**；屏幕旋转 180° 倒装、模块主体向上**伸出板顶约 22.6mm**，ESP32-S3 开发板**横向**安装（USB-C 朝右）。固件 `LCD_MADCTL_INIT` 已设为 `0xC0`（倒装 MY|MX + RGB 顺序）适配倒装屏幕。PCB 工程由嘉立创 EDA 专业版制作，仓库未附 Gerber，需要打样时请用 EDA 打开工程导出。

- **接线表**：[hardware/硬件连接表.md](hardware/硬件连接表.md)
- **PCB 设计说明**：[hardware/pcb/PCB设计说明.md](hardware/pcb/PCB设计说明.md)
- **嘉立创 EDA 工程**：[hardware/pcb/魔塔50层掌机V2/魔塔50层掌机V2.eprj3](hardware/pcb/魔塔50层掌机V2/魔塔50层掌机V2.eprj3)
- **原理图预览**：[hardware/pcb/schematic.png](hardware/pcb/schematic.png)

引脚速查：

| 功能 | ESP32 GPIO | 功能 | ESP32 GPIO |
|---|---|---|---|
| LCD SCL | GPIO12 | 按键 上 | GPIO4 |
| LCD SDA(MOSI) | GPIO11 | 按键 下 | GPIO5 |
| LCD CS | GPIO10 | 按键 左 | GPIO6 |
| LCD DC | GPIO9 | 按键 右 | GPIO7 |
| LCD RES | GPIO14 | 按键 A | GPIO1 |
| LCD BLK(PWM) | GPIO13 | 按键 B | GPIO2 |
| LCD 3V3 / GND | 3V3(脚43/44) / GND | 按键 MENU | GPIO21 |

## 五、说明与来源

- 游戏地图/数值/剧情文本与经典像素素材来源于 MIT 许可的上游开源复刻项目（`yunny0/magic-tower-50-remaster`，其地图/数据库与 155 张 PNG 来自 MIT 许可的 `tacthgin/MagicTower`，版权声明 Copyright (c) 2021 陈起慧；并参考 h5mota 50 层数据核验）。本工程对其数据进行预处理并重新实现为可移植 C++ 引擎与 ESP32 固件。详见 [docs/ATTRIBUTION.md](docs/ATTRIBUTION.md)。
- 本项目代码（固件、工具脚本、PCB 生成脚本）采用 MIT License。
- 原作《魔塔》相关名称与素材权利归原作者所有，本项目仅用于学习与个人怀旧用途。
