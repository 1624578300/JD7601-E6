# JD7601 E6 · Six-color e-paper photo frame

> **AI disclosure** — AI (OpenAI Codex) generated the custom code in this project. OSPTEK reference code and sample artwork, ST drivers, and CMSIS components retain their original credits and licenses.

[中文](README.md) · **English**

Display a 720 × 480 image on a 3.7-inch OSPTEK EPD037A02 with an STM32G070CBT6. The host prepares the picture. The MCU decodes eight rows at a time into a 2,880-byte transfer buffer. This keeps a six-color image and the demo firmware within 128 KiB of flash.

![Original OSPTEK sample artwork used for the demo](tools/image.png)

*Source artwork from OSPTEK. The physical panel approximates these colors with six inks.*

## Choose a mode

| Make variable MODE | Host processing | Stored frame | MCU function |
|---|---|---:|---|
| color_v2 | V2 color tuning and blue-noise-assisted serpentine error diffusion | 115,200 B | e6_color_show |
| bw_fs | Floyd–Steinberg | 43,200 B | bw_bitmap |
| bw_blue | 64 × 64 blue-noise mask | 43,200 B | bw_bitmap |
| bw_dbs | Two-scale direct binary search | 43,200 B | bw_bitmap |

All four modes use the full panel waveform. On the original V2 board, an 8 MHz transfer took about 222 ms and the physical refresh took about 28.87 seconds. This makes the display a good fit for photographs and slowly changing dashboards. Region overlays also refresh the entire panel.

## Wire and build

| Signal | SPI1 SCK | MOSI | CS | DC | RST | BUSY |
|---|---|---|---|---|---|---|
| STM32G070 | PA5 | PA7 | PA4 | PB0 | PB1 | PB2 |

Use the matching panel module and a common ground. Check the supply against your board schematic. SPI uses mode 0, 8-bit transfers and MSB first. BUSY is active low on the reference board.

For the supplied STM32 board, choose one HEX file from [firmware](firmware) or build with GNU Make and Arm GNU Toolchain in Windows PowerShell 7.

~~~powershell
make -s SHELL=cmd.exe -j4 MODE=color_v2 "OPT=-Og -Werror"
~~~

Flash build_color_v2/6e-E-ink.hex with ST-Link. The demo displays one frame and puts the panel to sleep. Keep power and the MCU clock running throughout the refresh. The prebuilt HEX files retain the original sample.

## Supply a new image

Use a 720 × 480 opaque RGB image. With Python 3.10+ installed, run the following from the repository root, then rebuild your chosen mode. The converter replaces all four asset sets.

~~~powershell
./tools/pack.ps1 -ImageFile D:/photo.png
~~~

Alternatively, write row-major RGB888 to tools/input.rgb and run python tools/encode.py. The encoder rotates the frame by 180 degrees for the reference mounting. Each folder in assets contains image.inc for the C build, image.bin for external storage and spi.bin for regression tests. The last file is a 172,800-byte wire reference.

Color triples use 36a + 6b + c. The six indices map to panel codes 0, 1, 2, 3, 5 and 6. Monochrome data is MSB first, with one for black.

## Port to another MCU

Compile common/screen_driver.c with the include directory. Add color/e6_color.c with its local triples.inc for color, or bw/screen_bw.c for monochrome. Include both for a dual-format application. The API is blocking and single-caller.

Choose one port. The STM32 implementation is in ports/stm32g070. The [RISC-V adapter](ports/riscv) needs a vendor BSP implementing every function in board.h. Set E6_BOARD_SPI_MHZ to the real clock. For a custom port, implement [e6_port.h](include/e6_port.h) directly. Start at 2 MHz, verify signal quality and wait for the final SPI bit before releasing CS. Preserve the 1 ms clock, BUSY transitions, power-off timeout and reset fallback.

Call screen_driver_init(), display one valid packed frame with e6_color_show() or bw_bitmap(), then call screen_driver_deep_sleep() on success. Check every return value. Stop on fault. See [the display example](Core/Src/album.c) and [the application](Core/Src/main.c).

## Verification

Install Python Unicorn and put arm-none-eabi-nm on PATH. Substitute the same mode in both arguments. The historical --bw flag selects demo slot 4 for all four modes.

~~~powershell
py qa_test.py build_color_v2/6e-E-ink color_v2 --bw --filtered
./check-rv32.ps1 -CC riscv64-unknown-elf-gcc
~~~

The four STM32 builds passed offline polling and DMA tests. The portable modules and adapter compiled for RV32IMAC/ILP32. The refactored library has not been validated on target hardware. The RISC-V check builds objects only and requires a board-specific implementation to link.

## Attribution

The sample artwork and reference driver come from [OSPTEK](https://github.com/osptek/display-epd-3.7inch-480x720/tree/4927d9180c04882e42766624b339f507b6865716). Adaptations include the STM32 transport, portable interface, image packing and dithering. See [OSPTEK attribution](LICENSE) for CC BY 4.0 terms on that material. ST and CMSIS components retain the notices and licenses under Drivers.
