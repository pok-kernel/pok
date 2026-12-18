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

.text
/* a0 holds the POK service number, a1..a5 its arguments, a7 the arity. */
.macro syscall n
.global pok_syscall\n
.type pok_syscall\n, @function
pok_syscall\n:
    li a7, \n
    ecall
    ret
.size pok_syscall\n, .-pok_syscall\n
.endm

syscall 0
syscall 1
syscall 2
syscall 3
syscall 4
syscall 5

.section .note.GNU-stack, "", @progbits
