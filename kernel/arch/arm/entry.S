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

.syntax unified
.thumb

.section .vectors, "a", %progbits
.global _vectors
_vectors:
.word _kstack, Reset_Handler
.word Fault_Handler, Fault_Handler, PartitionFault_Handler, PartitionFault_Handler, PartitionFault_Handler
.word 0, 0, 0, 0
.word SVC_Handler, Fault_Handler, 0, Fault_Handler, SysTick_Handler

#ifdef POK_ARM_LAB
/* STM32L475 external IRQs, with safe defaults for unused lines. */
.rept 28
.word Fault_Handler
.endr
.word Lab_TIM2_Handler
.rept 8
.word Fault_Handler
.endr
.word Lab_USART1_Handler
.rept 44
.word Fault_Handler
.endr
#endif

#ifdef POK_ARM_RP2350
/* RP2350 Boot ROM IMAGE_DEF: secure Arm executable, single-block loop. */
.section .image_def, "a", %progbits
.balign 4
.word 0xffffded3
.word 0x10210142
.word 0x000001ff
.word 0
.word 0xab123579
#endif

.text
.thumb_func
.global Reset_Handler
Reset_Handler:
    cpsid i
#ifdef POK_ARM_RP2350
    movs r0, #0
    msr msplim, r0
    msr psplim, r0
#endif
    ldr r0, =0xe000ed08       @ VTOR
    ldr r1, =_vectors
    str r1, [r0]
    ldr r0, =_data_load
    ldr r1, =_data_begin
    ldr r2, =_data_end
1:  cmp r1, r2
    ittt lo
    ldrlo r3, [r0], #4
    strlo r3, [r1], #4
    blo 1b

    ldr r1, =_bss_begin
    ldr r2, =_bss_end
    movs r3, #0
2:  cmp r1, r2
    itt lo
    strlo r3, [r1], #4
    blo 2b

    bl pok_boot
    ldr r0, =_idlestack
    msr psp, r0
    movs r0, #2              @ Privileged thread mode, using PSP
    msr control, r0
    isb
    bl pok_arm_start_tick
    b pok_arch_idle

/* Arm Cortex-M4 erratum 838869 (STM32L475 ES0250 §2.1.3):
 * drain buffered stores before each exception return. Otherwise a late
 * change in the pending interrupt can select the wrong vector. */
.macro exception_return
    dsb
    bx lr
.endm

/* Both handlers run at the same priority, on MSP. Exceptions from thread
 * mode stack r0-r3,r12,lr,pc,xPSR on PSP; preserve the remaining registers
 * there too. The C scheduler returns the saved PSP of the elected thread. */
.macro exception name, handler
.thumb_func
\name:
    push {r3, lr}
    mrs r0, psp
    mov r1, lr
    bl pok_arm_check_psp
    mrs r0, psp
    stmdb r0!, {r4-r11}
    bl \handler
    bl pok_arm_prepare_return
    pop {r3, lr}
    ldmia r0!, {r4-r11}
    msr psp, r0
    exception_return
.endm

exception SVC_Handler, pok_arm_syscall
exception SysTick_Handler, pok_arm_tick

#ifdef POK_ARM_LAB
.macro lab_irq name, handler
.thumb_func
\name:
    push {r3, lr}
    bl \handler
    pop {r3, lr}
    exception_return
.endm
lab_irq Lab_TIM2_Handler, pok_lab_tim2_irq
lab_irq Lab_USART1_Handler, pok_lab_usart1_irq
#endif

.thumb_func
PartitionFault_Handler:
    push {r3, lr}
    mov r0, lr
    mrs r1, ipsr
    stmdb sp!, {r4-r11}
    mov r2, sp
    bl pok_arm_partition_fault
    add sp, sp, #32
    bl pok_arm_prepare_return
    pop {r3, lr}
    ldmia r0!, {r4-r11}
    msr psp, r0
    exception_return

.thumb_func
Fault_Handler:
    b pok_arm_fault

.section .note.GNU-stack, "", %progbits
