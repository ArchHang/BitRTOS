/* F446 HSI smoke image. Other targets only use this artificial memory map for linking. */
ENTRY(port_probe_reset)

MEMORY
{
    FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 512K
    RAM (rw)   : ORIGIN = 0x20000000, LENGTH = 128K
}

probe_msp = ORIGIN(RAM) + LENGTH(RAM);

SECTIONS
{
    .vectors : { KEEP(*(.vectors)) } > FLASH
    .text : { *(.text*) *(.rodata*) } > FLASH
    .ARM.extab : { *(.ARM.extab*) } > FLASH
    .ARM.exidx : { *(.ARM.exidx*) } > FLASH
    .result (NOLOAD) : { KEEP(*(.result)) } > RAM
    .data : ALIGN(8)
    {
        probe_data = .;
        *(.data*)
        . = ALIGN(4);
        probe_data_end = .;
    } > RAM AT> FLASH
    probe_load = LOADADDR(.data);

    .bss (NOLOAD) : ALIGN(8)
    {
        probe_bss = .;
        *(.bss*) *(COMMON)
        . = ALIGN(4);
        probe_bss_end = .;
    } > RAM

    ASSERT(SIZEOF(.vectors) == 64, "Unexpected exception table")
    ASSERT(ADDR(.result) == ORIGIN(RAM) && SIZEOF(.result) == 24, "Unexpected SWD result")
    ASSERT(probe_bss_end <= probe_msp - 4096, "Keep 4 KiB for MSP")
}
