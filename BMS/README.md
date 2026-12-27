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

Temperature telemetry uses VESC Tool format v1: IC, Cell Min, Cell Max,
MOSFET (GP3), and Ambient. Cell Min/Max are the extrema of the two pack probes
(GP1 and GP4); Ambient is marked unavailable because the board has no ambient
sensor.

The `bms_stats` terminal command reports lifetime charged and discharged Ah
and Wh, total throughput, configured pack capacity and equivalent full cycles:
`(charged Ah + discharged Ah) / (2 × pack capacity in Ah)`. This includes
regenerative charging. Set capacity to the original pack rating; changing it
recalculates the entire history. Invalid capacity displays `--` for cycles.
Totals start when tracking began, survive trip-counter resets and are saved
on orderly shutdown. An unexpected reset can lose the current session.

VESC Tool's charging and balancing switches persist across charger reconnects
and BMS restarts. Disabling balancing also blocks per-cell overrides. Enabling
either switch restores permission; protection limits and the configured balance
mode still apply. VESC status shows disabled functions unless a fault takes
priority. `hw_status` shows both permissions separately.

Under **General → Balancing**, the DVC1124 IC temperature limits default to
**60°C pause / 50°C resume**. The first reading at or above the pause limit
stops all bleed channels, including forced cells. A fresh reading at or below
the resume limit allows normal balancing decisions again while the BMS is
awake. Set resume at least 1°C below pause. Missing scans for more than 5 s
also inhibit balancing. The existing high-temperature fault for the battery
probes, MOSFET board or IC blocks both charging and balancing.

Low-temperature recovery requires **both** battery probes above the applicable
recovery threshold. None of these temperature checks switches off discharge.

The DVC1124 scans cell voltages and temperatures every **256 ms** when
no cells are balancing, including during charging. While any bleed channel
is active (automatic or forced), it scans every **2,048 ms** to preserve
the time available for balancing between scans. CC2 current measurements
remain at 256 ms. The firmware checks the period after each successful
scan and balance decision, so switching back can take one slow scan.
`bms_cell_res` shows the interval between the last two successful voltage
reads (0 until the second read) and the number of failed period writes.
Allow for the 20 ms polling granularity when checking the interval.

The cell-resistance measurement algorithm is **experimental and a work in
progress**. Its estimates are not validated or calibrated and must not be
treated as authoritative cell-health measurements or used as the basis for
safety-critical decisions.

The VESC `COMM_REBOOT` command is accepted only while the BMS is fully on,
the charger is disconnected and the controller is not moving. It inhibits new
balance decisions and waits for all active bleed channels to stop before
saving counters and resetting. Startup recognizes the retained reboot marker
and runs the normal power-on sequence rather than entering the ordinary
post-reset shutdown path.

The `bms_cell_res` VESC Tool terminal command reports per-cell effective DCIR
estimates. The estimator accepts stable discharge-current rises of at least
5 A and uses the first fresh cell-voltage scan at least 1 s after the rise.
The estimator allows up to 5 s between scans. It ignores
events while balancing and retains the latest five accepted estimates per cell
in RAM; values are not persisted across reboot.
The reported spread and quality label are diagnostic indicators, not calibrated
uncertainties. Validate estimates against controlled load-step measurements
before using them for SOH or heat-loss decisions.

Accepted resistance events are stored in a CRC-protected flash journal. The
journal retains the latest five pack-wide events for per-cell statistics across
reboots. Its append page is separate from the one-page config area and the
coulomb-counter page; one additional 2 KiB storage page is reserved for future
use. The journal appends records until its page fills, then compacts the newest
five entries before continuing.
