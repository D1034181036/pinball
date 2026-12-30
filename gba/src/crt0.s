@ Cartridge header (filled in by tools/fix_header.py) and startup code.
  .section .crt0, "ax"
  .global _start
  .arm
  .cpu arm7tdmi
_start:
  b start
  .space 188

start:
  mov r0, #0x04000000
  ldr r1, =0x4317             @ fast ROM wait states, prefetch on
  add r2, r0, #0x200
  strh r1, [r2, #4]
  ldr sp, =__stack_top

  ldr r0, =__iwram_start      @ copy code and data to internal RAM
  ldr r1, =__iwram_end
  ldr r2, =__iwram_load
1: cmp r0, r1
  ldrlo r3, [r2], #4
  strlo r3, [r0], #4
  blo 1b

  ldr r0, =__bss_start
  ldr r1, =__bss_end
  mov r3, #0
2: cmp r0, r1
  strlo r3, [r0], #4
  blo 2b

  ldr r0, =main
  mov lr, pc
  bx r0
3: b 3b
  .pool
