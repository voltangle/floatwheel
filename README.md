# Floatwheel LCM Firmware

## Requirements

- Arm GNU Toolchain (`arm-none-eabi-gcc`, `arm-none-eabi-objcopy`, and
  `arm-none-eabi-size`)
- GNU Make

## Build

Build the ADV2 firmware from the repository root:

```sh
make -C LCM
```

Select another supported target with `TARGET=ADV-P42A`, `TARGET=ADV-DG40`,
`TARGET=GTV`, `TARGET=PintV`, or `TARGET=XRV`, for example:

```sh
make -C LCM TARGET=ADV-P42A
```

To build every supported target, use `LCM/build.sh` on Linux/macOS or
`LCM/build.bat` on Windows. The `.elf`, `.map`, `.hex`, and raw `.bin` artifacts
are written to a target-specific directory under `LCM/build-gcc/`.

The linker enforces the HK32F030MF4P6's 16 KiB flash limit. The build uses the
Arm GNU Toolchain's nano C library to keep the image small.

## Flashing

`LCM/flash.sh` and `LCM/flash.bat` use pyOCD and ST-Link tools and currently
accept Intel HEX files. A raw `.bin` must be flashed at the device's flash base
address (`0x08000000`).
