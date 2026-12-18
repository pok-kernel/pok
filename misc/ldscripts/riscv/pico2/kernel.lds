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

ENTRY(_start)


MEMORY
{
  flash (rx) : ORIGIN = pok_flash_base, LENGTH = 4M
  ram (rwx) : ORIGIN = pok_ram_base, LENGTH = 32K
}

_partition_ram = ORIGIN(ram) + LENGTH(ram);

SECTIONS
{
  .text :
  {
    KEEP(*(.entry))
    KEEP(*(.image_def))
    *(.text .text.* .rodata .rodata.*)
    . = ALIGN(4);
    __archive2_begin = .;
    KEEP(*(.archive2))
  } > flash
  .data :
  {
    _data_begin = .;
    *(.data .data.* .sdata .sdata.*)
    . = ALIGN(4);
    _data_end = .;
  } > ram AT > flash
  _data_load = LOADADDR(.data);
  .bss (NOLOAD) :
  {
    _bss_begin = .;
    *(.bss .bss.* .sbss .sbss.* COMMON)
    . = ALIGN(16);
    _bss_end = .;
    . += 8K;
    _idlestack = .;
    . += 8K;
    _kstack = .;
  } > ram
}
