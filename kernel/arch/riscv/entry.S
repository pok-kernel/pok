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

.section .entry, "ax", @progbits
.balign 4
.globl _start
_start:
    j reset

/* RP2350 IMAGE_DEF: RV32 executable and explicit entry PC and SP. */
.section .image_def, "a", @progbits
.balign 4
.word 0xffffded3
.word 0x11010142
.word 0x00000344
.word _start
.word _kstack
.word 0x000004ff
.word 0
.word 0xab123579

.text
.balign 4
reset:
    csrci mstatus, 8
    csrw mie, zero
    csrr t0, mhartid
    bnez t0, park
    la sp, _kstack
    la t0, trap
    csrw mtvec, t0
    csrw mscratch, sp
    la a0, _data_load
    la a1, _data_begin
    la a2, _data_end
1:  bgeu a1, a2, 2f
    lw t0, 0(a0)
    sw t0, 0(a1)
    addi a0, a0, 4
    addi a1, a1, 4
    j 1b
2:  la a1, _bss_begin
    la a2, _bss_end
3:  bgeu a1, a2, 4f
    sw zero, 0(a1)
    addi a1, a1, 4
    j 3b
4:  call pok_boot
    call pok_riscv_start
    j restore

/* The first instruction switches away from the untrusted U-mode stack.
 * Both the temporary trap frame and persistent contexts live in kernel RAM. */
.balign 4
trap:
    csrrw sp, mscratch, sp
    beqz sp, park              // Do not use a U-mode stack on a nested trap.
    addi sp, sp, -144
    .irp r,1,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    sw x\r, (4*\r)(sp)
    .endr
    csrr t0, mscratch
    sw t0, 8(sp)
    csrw mscratch, zero
    csrr t0, mepc
    sw t0, 128(sp)
    csrr t0, mstatus
    sw t0, 132(sp)
    mv a0, sp
    csrr a1, mcause
    call pok_riscv_trap
restore:
    mv sp, a0
    lw t0, 128(sp)
    csrw mepc, t0
    lw t0, 132(sp)
    csrw mstatus, t0
    la t0, _kstack
    csrw mscratch, t0
    .irp r,1,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    lw x\r, (4*\r)(sp)
    .endr
    lw sp, 8(sp)
    mret

park:
    wfi
    j park

.section .note.GNU-stack, "", @progbits
