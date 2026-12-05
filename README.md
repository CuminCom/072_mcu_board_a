# 072_mcu_board_a：单片机综合任务 A 板

目标为之前练习用的 STM32F103C8T6 蓝板（8 MHz HSE，72 MHz 系统时钟），外围为 3.3 V 双轴模拟摇杆、128×64 I2C SSD1306、三个接地按键、两颗外接 LED。本工程负责 A 板，B 板需要使用 [对接协议 v1](PROTOCOL.md)。

## 接线

先断电，按排针**丝印**接线。3V3 与 5V 不能混用，A 板外设的 GND 都接 A 板 GND。

| 部件 | A 板接法 |
| --- | --- |
| D1、D2 | `PA6 → 330Ω → D1 正极`、`PA7 → 330Ω → D2 正极`，两颗 LED 负极接 `GND`；要用外接 LED，不是 PWR/PC13 板载灯。 |
| K1、K2、K3 | 分别 `PA0`、`PA1`、`PA2`；每个按键另一端接 `GND`。四脚轻触开关用两个不同触点组，不能选内部常通的一对。内部上拉已启用。 |
| 摇杆 | `VCC → 3V3`，`GND → GND`，`VRx → PA4`，`VRy → PA5`，`SW` 不接。上电时松开摇杆，程序自行采集中心值。 |
| OLED | `VCC → 3V3`，`GND → GND`，`SCL → PB6`，`SDA → PB7`。支持 SSD1306 7 位地址 `0x3C`/`0x3D` 自动探测。若 OLED 模块没带 I2C 上拉，两根线各加一颗 `4.7kΩ` 电阻到 3V3。 |
| A/B 串口 | `A PA9/TX → B RX`，`A PA10/RX ← B TX`，`A GND ↔ B GND`。两板都用 F103 USART1 时，就是 `PA9 ↔ PA10` 交叉。两板不互接电源线。 |
| DAPLink | `SWDIO → SWDIO/PA13`，`SWCLK → SWCLK/PA14`，`GND → GND`。若调试器的 3V3 脚是供电输出，不要和板载 USB 同时供电；若是 `VTref` 输入，则按调试器说明接目标板 3V3。 |

## 烧录

在其他电脑上克隆本仓库后，先安装 Arm GNU Toolchain 和 `mingw32-make` 并加入 `PATH`。若用 VS Code 调试，需按本机安装位置更新 `.vscode/` 的路径；若使用命令行烧录，可用 `OPENOCD` 和 `OPENOCD_SCRIPTS` 覆盖 `GNUmakefile` 的默认路径。固件不随仓库提交，由本机构建生成。

1. 在 VS Code 打开此工程目录而不是 `stm32_learning`；接好 DAPLink，`BOOT0` 设为 0，给 A 板供电。
2. 在工程目录执行 `mingw32-make flash`，自动编译并用 OpenOCD 烧录、校验、复位运行。也可在 VS Code 运行任务 `Flash 072 (DAPLink, run)`。如果用 OpenOCD 支持的 ST-Link，可用 `mingw32-make flash-stlink`。
3. 要断点调试，在 VS Code 选择 `DAPLink`、`ST-Link` 或 `J-Link` 后按 F5；会停在 `main()`，继续运行需再按一次 F5。只烧录时用第 2 步即可，不用改 CubeMX。

`mingw32-make` 生成 `build/072_mcu_board_a.elf`、`.hex`、`.bin`；手动烧录可以选 `.hex`。`.bin` 为无地址的原始镜像，手动烧录基地址 `0x08000000`。

## 首次上板检查

1. A 单独上电：OLED 应显示 `Gear: 0`、`Angle: 90`、`Ctrl: K1`、`Act: LED`、`Cycles: 0`、`Comm: N`。灯不亮、按键不改变状态是失联保护，不是烧录失败。
2. 接上使用 v1 协议的 B 板并通电：两屏变 `Comm: Y`，其余五项仍是初始值。若只有 N，先查 TX/RX 是否交叉、是否共地，再查 B 是否返回对应 seq 的 ACK。旧的 `B5 5A` 心跳不会被接受。
3. 短按 K1 看挡位循环；选 2 挡，确认 D1→D2→D3→D4 每颗 1 秒，再长按 K1 反向并确认计数递减。切换 K2、K3 后查摇杆和舵机；Y 轴闪烁或舵机模式不增加计数。
4. 先保持一组灯在呼吸或舵机在扫描，再分别切 A、B 电源：仍供电的一侧应显示 N 并归初始状态。恢复供电后应显示 Y，计数归 0、舵机回 90°、灯灭。断电测试不要让调试器给目标板反向供电。

摇杆正向定义为相应轴电压增大；初次推杆可看现象给摇杆标记 X+/X-/Y+/Y-。OLED 黑屏先核对模块型号、SCL/SDA 和上拉；SH1106、SPI 屏不在此版支持范围。应用的持续扫描为 2 秒一整轮；从非 90° 切入时先移到 90°，再按指定方向起扫。

## 代码与验证

- `072_mcu_board_a.ioc`：选用本机 STM32Cube F1 V1.8.7。`Core/Src/main.c` 只在 `USER CODE` 区调用应用，`GNUmakefile` 在 CubeMX 生成的 `Makefile` 外接入 `App/` 代码和烧录/测试目标。
- `App/board_a.c` 管理按键、摇杆、呼吸/闪烁和舵机目标；`board_link.c` 管通信，并提供 B 板可复用的接收状态机；`board_hw.c` 接硬件驱动；`oled_status.c` 更新变化的显示行。
- `mingw32-make test` 在本机 GCC 上跑 A/B 对拍，不依赖开发板。真实 OLED、LED 电路、摇杆电压与舵机端点仍需实测；本工程未实现考核文档的 FreeRTOS 队列或链表进阶项。
