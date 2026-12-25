# BMS firmware (GCC)

The GCC-only build produces both the ADV2 application and its bootloader.
Install GNU Arm Embedded Toolchain, GNU Make, and Python 3, then run from this
directory:

```sh
make
```

Or run `./build.sh` on macOS/Linux. On Windows, run `build.bat` from a shell
where `make` and the `arm-none-eabi` tools are on `PATH`.

The output files are:

| Firmware | ELF | Intel HEX | Binary |
|---|---|---|---|
| ADV2 application | `build/adv2/bms_adv2.elf` | `build/adv2/bms_adv2.hex` | `build/adv2/bms_adv2.bin` |
| Bootloader | `build/bootloader/bms_bootloader.elf` | `build/bootloader/bms_bootloader.hex` | `build/bootloader/bms_bootloader.bin` |

Build only one image with `make app` or `make bootloader`. Set `PREFIX` to
override the toolchain prefix, for example `make PREFIX=arm-none-eabi-`.
Override optimization/debug flags with `CFLAGS`, e.g.
`make CFLAGS="-Og -g3"`. Run `make clean` to remove generated files.

The linker scripts preserve the firmware's existing flash layout and fixed
SRAM objects. The startup and target flags use the Cortex-M4 single-precision
FPU and the project's short-enum/unsigned-char ABI options.

The ADV2 build compresses `Source/Config/settings.xml` in the qCompress-compatible
format and embeds it as a read-only ARM object with GNU `objcopy`. The generated
payload and object are placed under `build/config/`; no generated XML byte array
is checked into the source tree.
