OUTPUT_ARCH(arm)
ENTRY(_start)

MEMORY {
  rom   (rx)  : ORIGIN = 0x08000000, LENGTH = 32M
  iwram (rwx) : ORIGIN = 0x03000000, LENGTH = 32K
}

__stack_top = 0x03007f00;

SECTIONS {
  .text : {
    KEEP(*(.crt0))
    *(EXCLUDE_FILE(*game.o *libgcc.a:*) .text EXCLUDE_FILE(*game.o *libgcc.a:*) .text.*)
    *(EXCLUDE_FILE(*game.o) .rodata EXCLUDE_FILE(*game.o) .rodata.*)
    . = ALIGN(4);
  } > rom

  /* The physics runs from internal RAM: 32 bit wide, no wait states. */
  .iwram : ALIGN(4) {
    __iwram_start = .;
    *(.text .text.* .rodata .rodata.* .iwram)
    *(.data .data.*)
    . = ALIGN(4);
    __iwram_end = .;
  } > iwram AT > rom
  __iwram_load = LOADADDR(.iwram);

  .bss (NOLOAD) : ALIGN(4) {
    __bss_start = .;
    *(.bss .bss.* COMMON)
    . = ALIGN(4);
    __bss_end = .;
  } > iwram

  ASSERT(__bss_end < 0x03007000, "IWRAM is full")
  /* libgcc's 64 bit division pushes sp, which the old gpSP in many handhelds stores wrongly: it returns to 0 and reboots. */
  ASSERT(!DEFINED(__udivmoddi4), "64 bit division is not allowed, it crashes on old gpSP")
  /DISCARD/ : { *(.ARM.exidx* .ARM.extab* .comment .note*) }
}
