// SPDX-License-Identifier: GPL-2.0
// Minimal Linux arm64 PID 1. No writable storage or network access.
.global _start
.text
_start:
    mov x0, #1
    adr x1, msg
    mov x2, #(endmsg-msg)
    mov x8, #64
    svc #0
    adr x0, delay
    mov x1, #0
    mov x8, #101
    svc #0
    ldr w0, =0xfee1dead
    ldr w1, =0x28121969
    ldr w2, =0x01234567
    mov x3, #0
    mov x8, #142
    svc #0
1:  b 1b
.balign 8
delay: .quad 30, 0
msg: .ascii "\n\nSPES PROBE | Linux 6.18 | initramfs reached\n"
     .ascii "No storage mounted. Restart in 30 seconds.\n"
endmsg:
