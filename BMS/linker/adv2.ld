ENTRY(Reset_Handler)

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 0x0000E000
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 0x00008000
}

/* Match the Keil scatter file's 16 KiB RW region; fixed objects live above it. */
_estack = 0x20004000;

SECTIONS
{
    .isr_vector ORIGIN(FLASH) :
    {
        KEEP(*(.isr_vector))
    } > FLASH

    .hw_identifier 0x08000160 :
    {
        KEEP(*(.hw_identifier))
    } > FLASH

    .text 0x08000180 :
    {
        . = ALIGN(4);
        *(.text.Reset_Handler)
        *(.text*)
        *(.rodata*)
        KEEP(*(.init))
        KEEP(*(.fini))
        . = ALIGN(4);
        _etext = .;
    } > FLASH

    .ARM.extab :
    {
        *(.ARM.extab*)
    } > FLASH

    .ARM.exidx :
    {
        __exidx_start = .;
        *(.ARM.exidx*)
        __exidx_end = .;
    } > FLASH

    .preinit_array :
    {
        PROVIDE_HIDDEN(__preinit_array_start = .);
        KEEP(*(.preinit_array*))
        PROVIDE_HIDDEN(__preinit_array_end = .);
    } > FLASH

    .init_array :
    {
        PROVIDE_HIDDEN(__init_array_start = .);
        KEEP(*(SORT(.init_array.*)))
        KEEP(*(.init_array*))
        PROVIDE_HIDDEN(__init_array_end = .);
    } > FLASH

    .fini_array :
    {
        PROVIDE_HIDDEN(__fini_array_start = .);
        KEEP(*(SORT(.fini_array.*)))
        KEEP(*(.fini_array*))
        PROVIDE_HIDDEN(__fini_array_end = .);
    } > FLASH

    _sidata = LOADADDR(.data);
    .data :
    {
        . = ALIGN(4);
        _sdata = .;
        *(.data*)
        . = ALIGN(4);
        _edata = .;
    } > RAM AT > FLASH

    .bss (NOLOAD) :
    {
        . = ALIGN(4);
        _sbss = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
    } > RAM

    PROVIDE(end = _ebss);
    .storage 0x20006000 (NOLOAD) : { KEEP(*(.storage)) } > RAM
    .logged_faults 0x20006400 (NOLOAD) : { KEEP(*(.logged_faults)) } > RAM
    .bootloader_trigger 0x20007FFC (NOLOAD) : { KEEP(*(.bootloader_trigger)) } > RAM

    /DISCARD/ : { *(.note*) *(.comment*) }
}

ASSERT(SIZEOF(.hw_identifier) <= 0x20, "hardware identifier section too large")
ASSERT(_etext <= 0x0800E000, "application overlaps reserved flash storage")
ASSERT(_ebss <= _estack, "application static RAM overlaps the stack region")
