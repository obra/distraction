/* Addresses from the matching CrossPoint Plus bootloader ELF. Only the
   pinned executable in the verified backup is supported by this fixture. */
ENTRY(_start)
select_slot = 0x2f06e472;
load_slot = 0x2f06e602;
SECTIONS {
    .text 0x10000 : { *(.text) *(.text.run) *(.text.finish*) *(.rodata*) }
    .data 0x20000 : { *(.data*) *(.sdata*) *(.bss*) *(.sbss*) }
    .encryption 0x2f06d5d4 : { *(.text.flash_encrypted) }
    .rtc 0x2f06db40 : { *(.text.update_rtc) }
    .invalid 0x2f06df58 : { *(.text.report_invalid) }
    .handoff 0x2f06dffe : { *(.text.handoff) }
    .write 0x2f06e250 : { *(.text.write_entry) }
    .read 0x2f06e2ea : { *(.text.read_entries) }
    .validate 0x2f06f08a : { *(.text.validate_image) }
    .fill 0x2f8004c0 : { *(.text.rom_fill) }
    .crc 0x2f800784 : { *(.text.rom_crc) }
}
