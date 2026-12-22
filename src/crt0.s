@ Cartridge header, startup code and interrupt dispatcher.
    .section .crt0, "ax"
    .arm
    .global _start
_start:
    b       rom_start
    .fill   156, 1, 0               @ logo, written by tools/gbafix.py
    .ascii  "GBANOID\0\0\0\0\0"     @ title (12)
    .ascii  "GBNE"                  @ game code
    .ascii  "00"                    @ maker code
    .byte   0x96, 0, 0              @ fixed value, unit code, device type
    .fill   7, 1, 0
    .byte   0                       @ version
    .byte   0                       @ header checksum, written by tools/gbafix.py
    .byte   0, 0

rom_start:
    mov     r0, #0x12               @ IRQ mode
    msr     cpsr_c, r0
    ldr     sp, =0x03007FA0
    mov     r0, #0x1F               @ system mode
    msr     cpsr_c, r0
    ldr     sp, =0x03007F00

    ldr     r0, =__data_lma         @ copy initialised data to RAM
    ldr     r1, =__data_start
    ldr     r2, =__data_end
1:  cmp     r1, r2
    ldrlo   r3, [r0], #4
    strlo   r3, [r1], #4
    blo     1b

    ldr     r1, =__bss_start        @ clear bss
    ldr     r2, =__bss_end
    mov     r3, #0
2:  cmp     r1, r2
    strlo   r3, [r1], #4
    blo     2b

    ldr     r0, =irq_handler
    ldr     r1, =0x03007FFC
    str     r0, [r1]

    ldr     r0, =main
    mov     lr, pc
    bx      r0
3:  b       3b

@ Acknowledge every pending interrupt, both in REG_IF and in the BIOS flags
@ that VBlankIntrWait polls.
irq_handler:
    mov     r0, #0x04000000
    ldr     r1, [r0, #0x200]        @ IE | IF << 16
    and     r1, r1, r1, lsr #16
    add     r2, r0, #0x200
    strh    r1, [r2, #2]
    ldrh    r2, [r0, #-8]           @ 0x03FFFFF8
    orr     r2, r2, r1
    strh    r2, [r0, #-8]

    tst     r1, #1                  @ vblank: point the sound DMA at the frame
    bxeq    lr                      @ of audio mixed since the last one
    ldr     r2, =snd_next
    ldr     r3, [r2]
    cmp     r3, #0
    bxeq    lr
    add     r0, r0, #0xBC           @ DMA1SAD; its control word is 10 bytes on
    mov     r1, #0
    strh    r1, [r0, #10]
    str     r3, [r0]
    ldr     r1, =0xB640
    strh    r1, [r0, #10]
    ldr     r1, =snd_flip           @ and hand the other buffer to the mixer
    ldr     r1, [r1]
    eor     r3, r3, r1
    str     r3, [r2]
    bx      lr

    .thumb
    .thumb_func
    .global bios_vblank_wait
bios_vblank_wait:
    swi     5
    bx      lr

    .pool
