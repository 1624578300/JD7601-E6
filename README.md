# JD7601 E6 · 六色电子纸相册

> **AI 生成声明**　本项目的自定义代码由 AI（OpenAI Codex）生成。OSPTEK 的参考代码和示例图片、ST 驱动及 CMSIS 组件保留各自的署名与许可。

**中文** · [English](README.en.md)

在 STM32G070CBT6 上用 2,880 字节传输缓冲显示 720 × 480 六色图像。电脑完成抖动和压缩，单片机每次解码 8 行，经 SPI 发送到 JD7601。仓库包含完整 STM32 工程、四种预编译固件和 RISC-V 适配接口。

A portable C driver and photo frame demo for the OSPTEK EPD037A02. [Read the English build and porting guide](README.en.md).

![用于四种模式的原始示例图，非实屏照片](tools/image.png)

*原始示例图来自 OSPTEK。实际屏幕通过六色像素组合呈现色彩。*

### 适合什么场景

适合相册、桌面摆件和低频更新的信息牌。重构前的彩色 V2 实板在 8 MHz SPI 下写图约 222 ms，物理刷新约 28.87 秒。黑白模式也要完整刷新，矩形覆盖只改变图像内容。请勿在刷新中暂停调试器或切断供电。

适用 EPD037A02 / JD7601，横向扫描 720×480。独立于旧工程和灯塔对照实验。默认只显示 V2。四个模式各自编译，单片机每次只带一张示例图。图像算法在电脑端执行，板端为阻塞式 C 驱动。黑白也走六色控制器原有完整波形，不是硬件快刷。

| 类型 | MODE | 电脑端算法 | MCU 端入口 | 图片字节 |
|---|---|---|---|---:|
| 彩色 | color_v2 | tools/color_v2.py，V2 调色与蓝噪声辅助蛇形误差扩散 | color/e6_color.c 的 e6_color_show | 115200 |
| 黑白 | bw_fs | tools/bw.py，蛇形 Floyd–Steinberg | bw/screen_bw.c 的 bw_bitmap | 43200 |
| 黑白 | bw_blue | tools/bw.py 与 blue.py，64×64 蓝噪声阈值 | bw_bitmap | 43200 |
| 黑白 | bw_dbs | tools/dbs.py，蓝噪声起点的双尺度搜索 | bw_bitmap | 43200 |

彩色不含 V2.1 或彩色 DBS。blue.py 提供两类共用的噪声表。黑白三种算法只影响输入图案，板端只需一个解码器。点、矩形和手绘回调见 include/screen_bw.h。

## 在 STM32G070 上运行
从本目录用 Windows PowerShell 7 和 GNU Arm GCC 执行。将 color_v2 换成上表任一 MODE。固件位于 build_对应模式/6e-E-ink.hex。firmware/ 保存原始四版 HEX，换图后应使用 build 目录的新文件。

    make -s SHELL=cmd.exe -j4 MODE=color_v2 "OPT=-Og -Werror"
    py qa_test.py build_color_v2/6e-E-ink color_v2 --bw --filtered

仿真需 Python 3.10+、Unicorn 和 arm-none-eabi-nm。--bw 是历史测试入口 4，彩色同样需要此参数。--filtered 对应实验版 BUSY 连续确认。运行示例在 Core/Src/main.c 和 Core/Src/album.c。板上引脚 PA4 CS、PA5 SCK、PA7 MOSI、PB0 DC、PB1 RST、PB2 BUSY。默认 SPI 8 MHz、DMA1 通道 1，单帧后休眠。

## 换图
自带 OSPTEK 龟兔赛跑样图。执行下列命令会替换四套 assets 数据。请使用不透明 720×480 横向 RGB 图。

    ./tools/pack.ps1 -ImageFile D:/picture.png

也可自行生成 tools/input.rgb（RGB888、行优先、无头），然后运行 py tools/encode.py。脚本按本板安装方向旋转 180° 后打包。image.inc 用于 C 数组，image.bin 用于外部存储，spi.bin 是校验用的 172800 字节线序数据，不能直接当作前两种输入。彩色每三像素存 36a+6b+c，索引 0..5 分别对应物理码 0、1、2、3、5、6。黑白 MSB 在前，1 黑 0 白。彩色与黑白都按 8 行一块发送，共 60 块。

## 移植到其他 RISC-V
1. 加入 include 路径，编译 common/screen_driver.c（共享协议、复位、BUSY、关电、休眠和区域合成）。按需加入 color/e6_color.c 和同目录 triples.inc、bw/screen_bw.c。可排除未使用的颜色模块。不要复制 STM32 的 Core、Drivers、启动文件和链接脚本。
2. 只选一个端口。ports/stm32g070/e6_stm32.c 是原板示例。ports/riscv/e6_riscv.c 是同步 SPI 适配器，需用目标厂商 SDK 实现 ports/riscv/board.h 的全部函数，并定义 E6_BOARD_SPI_MHZ 为实际频率。也可直接实现 include/e6_port.h。示例假定有效供电，不带错误返回的板级初始化失败时应在应用层拦截显示。
3. SPI 模式 0、8 位、MSB 先行，CS 低有效，DC 低命令高数据，软件控制片选。先用 2 MHz 验证再试 4/8 MHz。board_spi_send 必须限时等待最后一位移出并排空 FIFO，失败后恢复到可发 POF 的状态。DMA 需处理缓存一致性。1 ms 时基须在等待中持续运行。BUSY 原始低忙高闲，RST 低有效，睡眠时输出拉低、BUSY 模拟或关闭数字输入。保持 RST 低直到下一次重新初始化。如无电源开关，board_power 实现为空操作。引脚必须按目标硬件实现，不直接照搬 STM32 编号。
4. 运行 check-rv32.ps1 -CC <工具链路径> 可复查 RV32IMAC/ILP32 目标文件编译。目标板还需要 BSP、C 运行库、启动、时钟和链接脚本。未指定品牌，无可直接烧录的 RISC-V 固件。
5. 单线程调用。示例输入指针需在同步调用期间有效，彩色与黑白只选一个。失败后记录状态，不自动重试。外接 SD 或非映射 Flash 可用 screen_driver_stream_full 按块产生 2880 字节原生数据。区域更新仍要重建背景并执行全屏波形。

~~~c
#include "e6_color.h"
#include "screen_bw.h"
screen_status_t show_image(const uint8_t *p, size_t n, int mono)
{
    if (!p || n != (mono ? BW_BYTES : E6_COLOR_BYTES)) return SCREEN_BAD_STATE;
    screen_status_t rc = screen_driver_init();
    if (rc != SCREEN_OK) return rc;
    rc = mono ? bw_bitmap(p,n,0) : e6_color_show(p,n);
    return rc == SCREEN_OK ? screen_driver_deep_sleep() : rc;
}
~~~

保留 60 s 加电预算、2 s 关电预留、BUSY 拉低确认与 DRF 8 ms 空闲确认。这些为本项目保护值。运行时不要暂停 MCU。移植验收先测复位、SPI 尾部与三段 BUSY，再确认 POF 和休眠电流。
运行 qa_test.py 可重新生成测试记录。重构版已完成 STM32 编译、仿真与 RV32 对象编译，未上板。示例图片和驱动参考来自 OSPTEK 鱼鹰光电，CC BY 4.0，已改为分层驱动及上述编码格式，见 LICENSE。
https://github.com/osptek/display-epd-3.7inch-480x720/tree/4927d9180c04882e42766624b339f507b6865716

