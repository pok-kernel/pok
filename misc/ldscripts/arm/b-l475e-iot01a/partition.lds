/*
 *                               POK header
 *
 * The following file is a part of the POK project. Any modification should
 * be made according to the POK licence. You CANNOT use this file or a part
 * of a file for your own project.
 *
 * For more information on the POK licence, please see our LICENCE FILE
 *
 * Please follow the coding guidelines described in doc/CODING_GUIDELINES
 *
 *                                      Copyright (c) 2026 POK team
 */

ENTRY(__pok_partition_start)

MEMORY
{
  /* Remaining SRAM1 after the kernel: two 32 KiB slots. Reserve 8 KiB
     of each slot for the example's sole thread. */
  payload (rwx) : ORIGIN = 0x20008000 + 32K * partition_slot, LENGTH = 24K
}

PHDRS { payload PT_LOAD; }

SECTIONS
{
  .text : { *(.text .text.* .rodata .rodata.*) } > payload :payload
  /DISCARD/ : { *(.ARM.exidx* .ARM.extab*) }
  .data : { *(.data .data.*) } > payload :payload
  .bss (NOLOAD) : { *(.bss .bss.* COMMON) } > payload :payload
}
