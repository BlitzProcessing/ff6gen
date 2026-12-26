    .text
    .align 2
    .globl vram_copy
vram_copy:
    move.l  %d2,-(%sp)
    move.w  10(%sp),%d0
    move.w  14(%sp),%d1
    move.w  18(%sp),%d2
    move.w  %sr,-(%sp)
    ori.w   #0x0700,%sr
    lea     0xC00004,%a0
    move.w  #0x8F01,(%a0)
    move.w  %d2,%a1
    andi.w  #0x00FF,%d2
    ori.w   #0x9300,%d2
    move.w  %d2,(%a0)
    move.w  %a1,%d2
    lsr.w   #8,%d2
    ori.w   #0x9400,%d2
    move.w  %d2,(%a0)
    move.w  %d0,%d2
    andi.w  #0x00FF,%d2
    ori.w   #0x9500,%d2
    move.w  %d2,(%a0)
    lsr.w   #8,%d0
    ori.w   #0x9600,%d0
    move.w  %d0,(%a0)
    move.w  #0x97C0,(%a0)
    move.w  %d1,%d2
    andi.w  #0x3FFF,%d2
    move.w  %d2,(%a0)
    rol.w   #2,%d1
    andi.w  #3,%d1
    ori.w   #0x00C0,%d1
    move.w  %d1,(%a0)
1:  move.w  (%a0),%d0
    btst    #1,%d0
    bne.s   1b
    move.w  #0x8F02,(%a0)
    move.w  (%sp)+,%sr
    move.l  (%sp)+,%d2
    rts
