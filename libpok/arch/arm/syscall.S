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
.text

/* AAPCS puts arg4 and arg5 on the stack. Pass them in r4/r5 to SVC
 * along with the exact argument count in r12. */
.macro syscall n
.global pok_syscall\n
.thumb_func
pok_syscall\n:
    push {r4, r5}
.if \n >= 4
    ldr r4, [sp, #8]
.endif
.if \n >= 5
    ldr r5, [sp, #12]
.endif
    mov r12, #\n
    svc #0
    pop {r4, r5}
    bx lr
.endm

syscall 0
syscall 1
syscall 2
syscall 3
syscall 4
syscall 5

.section .note.GNU-stack, "", %progbits
