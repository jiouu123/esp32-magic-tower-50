# 魔塔50层掌机主板 V2.0 · PCB 设计说明（嘉立创 EDA 专业版）

> 工程：`hardware/pcb/魔塔50层掌机V2/魔塔50层掌机V2.eprj3`（友好名称：魔塔50层掌机V2；本地 `.eprj3` 文件夹工程）
> 设计依据：`hardware/硬件连接表.md`（V2.0 紧凑版）、`README.md`、`firmware/magic_tower/src/config.h`
> 全部由 `lceda-pro` 4.1.128 命令行（CLI + 扩展 API）完成；每步返回 JSON 证据保存在 `hardware/pcb/_logs/`。

## 1. 工程结构

```
hardware/pcb/
├─ 魔塔50层掌机V2/
│  ├─ 魔塔50层掌机V2.eprj3        # 工程索引
│  ├─ sch/Schematic1/P1.esch2     # 原理图（1 页，A4）
│  ├─ sch/Schematic1/Schematic1.ecfg
│  └─ pcb/PCB2.epcb2              # PCB（2 层）
├─ schematic.png                  # 原理图导出（1800px 宽）
├─ preview_pcb.png / preview_top.png  # PCB 顶层预览截图
├─ PCB设计说明.md                 # 本文件
└─ _logs/                         # 每步 CLI 返回 JSON、原理图网表、接线/布置中间数据
```

> 说明：Board / Schematic / PCB 的文档名仍为导入默认的 `Board1_1` / `Schematic1` / `P1` / `PCB2`（`modifyPcbName` 等改名接口在本客户端返回 `false`，不影响设计）；工程友好名称、工程标识与描述已按要求写入。

## 2. 设计参数

| 项目 | 取值 |
|---|---|
| 板框 | **90 × 92 mm** 矩形（满足嘉立创 2 层免费打样 ≤100×100mm）；板框层 `BOARD_OUTLINE(11)` |
| 层数 | 2 层（顶层 + 底层） |
| 设计规则 | 客户端内置 `JLCPCB Capability(Two Layers Board)`，布线后 DRC **0 违规** |
| 器件 | 33 个电学器件 + 6 个 3.2mm 非金属化定位孔（NPTH） |
| 焊盘 | 126 个电学焊盘：46 个 0805 SMD 焊盘（顶层）+ 80 个直插焊盘；另有 6 个 NPTH |
| 网络 | 17 个（与连接表一致，见第 4 节） |
| 走线 | 307 段（顶层 241、底层 66），线宽均 0.254mm（10mil） |
| 过孔 | 28 个，孔径 0.305mm（12mil）、外径 0.610mm（24mil） |
| 丝印 | 20 条顶层丝印文本（字号 34–46mil，线宽 6mil=0.152mm） |
| 供电 | 由 ESP32 开发板 USB-C 供电，主板仅取 3.3V（U1B 脚 21/22 = 板脚 43/44） |

嘉立创 2 层免费工艺核对：板尺寸 90×92mm ≤100×100mm；2 层；最小线宽 0.254mm ≥ 0.127mm（5mil）；最小线距由 DRC 按 0.152mm 规则通过；最小过孔孔径 0.305mm ≥ 0.3mm；无盲埋孔、无阻抗要求网络。

## 3. 器件与坐标（板坐标：x 自左向右 0→90mm，y 自上向下 0→92mm）

### 3.1 连接器 / 插座

| 位号 | 器件（立创编号） | 封装 | 中心 (x, y) mm | 旋转 | 说明 |
|---|---|---|---|---|---|
| U1T | 1×22P 2.54mm 排母 `YXY-PM2.54-1X22PIN-DIP-H8.5Y`（C56435446） | HDR-TH_22P-P2.54-V-F | (60.425, 59.64) | 180° | ESP32 上排母座；焊盘 1→22 自右向左 = 板脚 1→22 |
| U1B | 同上 | 同上 | (60.425, 82.5) | 180° | ESP32 下排母座；焊盘 1→22 自右向左 = 板脚 23→44 |
| LCD1 | 1×8P 2.54mm 排母 `KH-A2541HWV-8P`（C2833314） | HDR-TH_8P-P2.54-V-F | (46.455, 52.0) | 0° | 屏幕座；焊盘 1→8 自左向右 = BLK/CS/DC/RES/SDA/SCL/3V3/GND（倒装后顺序） |

ESP32-S3-N16R8 开发板横向插在 U1T/U1B 上：**天线朝左、USB-C 朝右**；板体范围约 x 31.85–89.0mm、y 57.10–85.04mm；两排母座行距 22.86mm，首脚 x=33.755mm、间距 2.54mm。

### 3.2 电阻 / 电容（全部 0805 贴片，顶层）

| 位号 | 参数（立创编号） | 中心 (x, y) mm | 旋转 | 备注 |
|---|---|---|---|---|
| R1 | 33Ω 1% `0805W8F330JT5E`（C17634，基础库） | (50.265, 56.2) | 90° | SCL 串联（焊盘 2 靠 LCD 侧 = LCD_SCL） |
| R2 | 33Ω 1% 同上 | (47.725, 56.2) | 90° | SDA 串联 |
| R3 | 10kΩ 1% `0805W8F1002T5E`（C17414，基础库） | (57.885, 63.5) | 90° | RES 上拉（开发板下方） |
| R4 | 10kΩ 1% 同上 | (60.425, 63.5) | 90° | CS 上拉（开发板下方） |
| R5 | 10kΩ 1% 同上 | (62.965, 63.5) | 90° | BLK 下拉（开发板下方） |
| R6–R9 | 10kΩ 1% 同上 | (6, 47) (12, 47) (18, 47) (24, 47) | 0° | UP/DOWN/LEFT/RIGHT 上拉 |
| R10–R12 | 10kΩ 1% 同上 | (69.3, 63.0) (74.3, 63.0) (80.2, 63.25) | 0° | A/B/MENU 上拉（开发板下方） |
| C1 | 10µF/16V X5R `CL21A106KOQNNNE`（C1713） | (59.2, 56.0) | 90° | 屏幕 3V3 储能 |
| C2 | 100nF/50V X7R `CL21B104KBCNNNC`（C1711） | (62.4, 56.0) | 90° | 屏幕 3V3 去耦 |
| C3 | 10µF/16V 同上 | (12.0, 60.0) | 0° | 主控 3V3 储能 |
| C4 | 100nF/50V 同上 | (12.0, 64.0) | 0° | 主控 3V3 去耦 |
| C5–C8 | 100nF/50V 同上 | (6, 51.5) (12, 51.5) (18, 51.5) (24, 51.5) | 0° | UP/DOWN/LEFT/RIGHT 消抖 |
| C9–C11 | 100nF/50V 同上 | (69.3, 67.5) (74.3, 67.5) (79.5, 67.5) | 0° | A/B/MENU 消抖（开发板下方） |

### 3.3 按键（6×6×5mm 四脚直插轻触开关，`6*6*5 直插环保260G 耐温复银` C69330，封装 SW-TH_4P-L6.1-W6.1-P4.50-LS6.3）

| 位号 | 功能 | 网络 | 中心 (x, y) mm | 旋转 | 左侧焊盘 1/3 | 右侧焊盘 2/4 |
|---|---|---|---|---|---|---|
| SW1 | 上 UP | BTN_UP | (14.5, 71.5) | 0° | BTN_UP | GND |
| SW2 | 下 DOWN | BTN_DOWN | (14.5, 85.0) | 0° | BTN_DOWN | GND |
| SW3 | 左 LEFT | BTN_LEFT | (6.0, 78.5) | 0° | BTN_LEFT | GND |
| SW4 | 右 RIGHT | BTN_RIGHT | (23.0, 78.5) | 0° | BTN_RIGHT | GND |
| SW5 | A（确认/翻页） | BTN_A | (79.0, 14.0) | 0° | BTN_A | GND |
| SW6 | B（取消/菜单） | BTN_B | (79.0, 28.0) | 0° | BTN_B | GND |
| SW7 | MENU（菜单） | BTN_MENU | (79.0, 42.0) | 0° | BTN_MENU | GND |

按键全部为“按下接地”低电平有效：每路 10kΩ 上拉到 3V3 + 100nF 消抖到 GND（与连接表第 3 节一致）。

### 3.4 非金属化定位孔（3.2mm NPTH）

| 孔 | 坐标 (x, y) mm | 用途 |
|---|---|---|
| H1 | (4.0, 4.0) | 板角安装孔（左上） |
| H2 | (86.0, 4.0) | 板角安装孔（右上） |
| H3 | (4.0, 88.0) | 板角安装孔（左下） |
| H4 | (86.0, 88.0) | 板角安装孔（右下） |
| H5 | (28.095, 49.58) | 屏幕模块下方安装孔支撑位（左） |
| H6 | (64.815, 49.58) | 屏幕模块下方安装孔支撑位（右） |

### 3.5 屏幕伸出说明

LCD 模块外廓 42.72×77.18mm，中心 x=46.455mm（x 25.095–67.815mm）。模块旋转 180° 倒装插入 LCD1（母座位于 y=52mm），模块主体自 y=52mm 附近向上伸出板顶边（y=0）约 **22.6mm**；对应模块上方的 2 个安装孔悬空于板外，仅下方 2 孔与板上 H5/H6 对应。固件 `LCD_MADCTL_INIT=0xC0`（MY|MX + RGB 顺序）与之匹配。

## 4. 原理图与网络表

原理图 `Schematic1/P1` 包含 33 个器件：U1T、U1B、LCD1、R1–R12、C1–C11、SW1–SW7。每个已用引脚通过 30 单位短导线 + 同名网络标签连接；未用引脚（25 个）显式设置 No-Connect。原理图 DRC（严格模式）**0 违规**；导出 Protel2 网表（`_logs/schematic_netlist.net`）核对为 **17 个网络 / 101 个已连接引脚**：

| 网络 | 引脚数 | 连接 |
|---|---|---|
| GND | 31 | U1T.1/2/22、U1B.1、LCD1.8、R5.2、C1–C4 各 2、C5–C11 各 2、SW1–SW7 各 2/4 |
| 3V3 | 16 | U1B.21/22、LCD1.7、R3–R12 的 1 脚、C1–C4 的 1 脚 |
| BTN_UP | 5 | U1B.19、R6.2、C5.1、SW1.1、SW1.3 |
| BTN_DOWN | 5 | U1B.18、R7.2、C6.1、SW2.1、SW2.3 |
| BTN_LEFT | 5 | U1B.17、R8.2、C7.1、SW3.1、SW3.3 |
| BTN_RIGHT | 5 | U1B.16、R9.2、C8.1、SW4.1、SW4.3 |
| BTN_A | 5 | U1T.19、R10.2、C9.1、SW5.1、SW5.3 |
| BTN_B | 5 | U1T.18、R11.2、C10.1、SW6.1、SW6.3 |
| BTN_MENU | 5 | U1T.5、R12.2、C11.1、SW7.1、SW7.3 |
| LCD_SCL | 2 | LCD1.6、R1.2 |
| LCD_SDA | 2 | LCD1.5、R2.2 |
| GPIO12 | 2 | U1B.5（板脚 27 = GPIO12）、R1.1 |
| GPIO11 | 2 | U1B.6（板脚 28 = GPIO11）、R2.1 |
| LCD_CS | 3 | U1B.7（板脚 29 = GPIO10）、LCD1.2、R4.2 |
| LCD_DC | 2 | U1B.8（板脚 30 = GPIO9）、LCD1.3 |
| LCD_RES | 3 | U1B.3（板脚 25 = GPIO14）、LCD1.4、R3.2 |
| LCD_BLK | 3 | U1B.4（板脚 26 = GPIO13）、LCD1.1、R5.1 |

引脚映射依据连接表与 `相关文件` 引脚图核对：U1T 焊盘 1→22（右→左）= 开发板脚 1→22；U1B 焊盘 1→22（右→左）= 开发板脚 23→44。未连接引脚（OPI PSRAM GPIO35–37、Strapping、USB、UART0、RGB 等及 5V/EN）已在原理图标记 NC，PCB 中保持悬空。

## 5. 布线、丝印与验证

- **布线**：使用极速自动布线引擎（`startAutoRouting({optimization:2})`，作业状态 `completed`，`violations 0`），完成 17 个网络全部布通；随后 `pcb_Drc.check` / `checkDetailed` 结果 `passed`，0 违规（Clearance / Physical / Connection / Netlist / Creepage 等全部为 0）。
- **非金属化孔**：H1–H6 为 MULTI 层圆孔，直径 3.2mm、孔壁不金属化，无网络。
- **顶层丝印**（20 条）：板名 `MAGIC TOWER 50F V2.0` 与 `ESP32-S3 + ST7789 2.4in`；倒装提示 `LCD OVERHANG 22.6MM` / `UPSIDE / ROT180`；LCD 引脚 `BLK CS DC RES SDA SCL 3V3 GND`；按键 `UP DOWN LEFT RIGHT A B MENU`；底部 `ESP32-S3-N16R8  USB-C>`。字体 34–46mil、线宽 6mil（满足嘉立创丝印最小线宽 0.15mm / 字符高 ≥0.8mm）。
- **验证证据**（`_logs/`）：
  - `final_verify.json` / `29_final_verify_output.json`：从工作区路径重新打开工程后的最终复核（33 器件、126 焊盘、307 走线、28 过孔、17 网络、PCB DRC passed、原理图 DRC passed）。
  - `21_drc_post.json` / `25_drc_post_silk.json`：布线后及加丝印后的 DRC 明细。
  - `20_route.json`：自动布线作业日志。
  - `15_place_pcb.json` / `17_dump_pads.json` / `pcb_pads.json`：全部 126 焊盘的坐标、网络、孔径。
  - `13_verify_schematic.json`、`schematic_netlist.net`：原理图 DRC 与网表。
  - `11_place_schematic.json`、`wire_*.json`：原理图放置/连线/NC 明细。

## 6. 复现与后续

- 重新打开工程：`lceda-pro open --path "C:/Users/1/Desktop/ai测试/hardware/pcb/魔塔50层掌机V2/魔塔50层掌机V2.eprj3"`
- 重新复核：在已打开对应 PCB/原理图页的会话中分别调用 `eda.pcb_Drc.check(true,false,false)` 与 `eda.sch_Drc.check(true,false,false)`。
- 本次按用户选择仅交付原理图与 PCB 工程（未导出 Gerber / BOM / 坐标 / STEP 等生产文件）；如需打样，可在客户端打开工程后直接导出 Gerber 与钻孔文件。
- 走线全部为 0.254mm；若希望 3V3/GND 主干加粗至连接表建议的 0.4mm，可在「设计规则 → 网络类」将 3V3/GND 宽度设为 0.4mm 后重新自动布线并复核 DRC。
