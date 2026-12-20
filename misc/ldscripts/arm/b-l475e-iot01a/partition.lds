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

/* Each 32 KiB slot contains two naturally aligned MPU regions. The
   data region reserves its top 8 or 12 KiB for the partition stacks. */
/* Keep in sync with pok_bsp_mem_alloc: the third slot occupies SRAM2. */
ASSERT(partition_slot >= 0 && partition_slot < 3, "STM32 partition slot out of range")
slot = partition_slot == 2 ? 0x10000000 : 0x20008000 + 32K * partition_slot;
stack_budget = DEFINED(partition_stack_budget) ? partition_stack_budget : 8K;
ASSERT(stack_budget == 8K || stack_budget == 12K, "invalid partition stack budget")
MEMORY
{
  code (rx) : ORIGIN = slot, LENGTH = 16K
  data (rw) : ORIGIN = slot + 16K, LENGTH = 16K - stack_budget
}

PHDRS
{
  code PT_LOAD FLAGS(5);
  data PT_LOAD FLAGS(6);
}

SECTIONS
{
  .text : { *(.text .text.* .rodata .rodata.*) } > code :code
  /DISCARD/ : { *(.ARM.exidx* .ARM.extab*) }
  .data : { BYTE(0); . = ALIGN(8); *(.data .data.*) } > data :data
  .bss (NOLOAD) : { *(.bss .bss.* COMMON) } > data :data
}
