    .text

    .globl fx_pairs
    .align 2
fx_pairs:
    movem.l %a2-%a3,-(%sp)
    move.l  12(%sp),%a0
    move.l  16(%sp),%a1
    move.l  20(%sp),%a3
    move.l  28(%sp),%a2
    moveq   #0,%d0
    tst.b   27(%sp)
    bne     2f
    .rept 8
    .rept 4
    move.b  (%a0)+,%d0
    move.b  0(%a1,%d0.w),(%a2)+
    .endr
    exg     %a1,%a3
    .endr
    movem.l (%sp)+,%a2-%a3
    rts
2:  .irp r,0,4,8,12,16,20,24,28
    move.b  \r+3(%a0),%d0
    move.b  0(%a1,%d0.w),(%a2)+
    move.b  \r+2(%a0),%d0
    move.b  0(%a1,%d0.w),(%a2)+
    move.b  \r+1(%a0),%d0
    move.b  0(%a1,%d0.w),(%a2)+
    move.b  \r(%a0),%d0
    move.b  0(%a1,%d0.w),(%a2)+
    exg     %a1,%a3
    .endr
    movem.l (%sp)+,%a2-%a3
    rts

.macro pk3row o0, o1, o2, o3
    move.b  (%a0)+,%d0
    move.b  %d0,%d3
    and.w   %d4,%d0
    move.b  0(%a1,%d0.w),\o0
    move.b  (%a0)+,%d0
    move.b  %d0,%d5
    and.w   %d4,%d0
    move.b  0(%a1,%d0.w),\o1
    move.b  (%a0)+,%d0
    move.b  %d0,%d6
    and.w   %d4,%d0
    move.b  0(%a1,%d0.w),\o2
    lsr.b   #2,%d3
    and.w   %d2,%d3
    lsr.b   #4,%d5
    andi.w  #0x0c,%d5
    lsr.b   #6,%d6
    or.b    %d5,%d3
    or.b    %d6,%d3
    move.b  0(%a1,%d3.w),\o3
    exg     %a1,%a3
.endm

    .globl fx_pk3
    .align 2
fx_pk3:
    movem.l %d2-%d6/%a2-%a3,-(%sp)
    move.l  32(%sp),%a0
    move.l  36(%sp),%a1
    move.l  40(%sp),%a3
    move.l  48(%sp),%a2
    moveq   #0,%d0
    moveq   #63,%d4
    moveq   #0x30,%d2
    tst.b   47(%sp)
    bne     2f
    .rept 8
    pk3row  (%a2)+, (%a2)+, (%a2)+, (%a2)+
    .endr
    movem.l (%sp)+,%d2-%d6/%a2-%a3
    rts
2:  .rept 8
    pk3row  3(%a2), 2(%a2), 1(%a2), (%a2)
    addq.l  #4,%a2
    .endr
    movem.l (%sp)+,%d2-%d6/%a2-%a3
    rts

.macro pk2byte o0, o1
    move.b  (%a0)+,%d0
    move.w  %d0,%d3
    lsr.b   #4,%d0
    move.b  0(%a1,%d0.w),\o0
    and.w   %d2,%d3
    move.b  0(%a1,%d3.w),\o1
.endm

    .globl fx_pk2
    .align 2
fx_pk2:
    movem.l %d2-%d3/%a2-%a3,-(%sp)
    move.l  20(%sp),%a0
    move.l  24(%sp),%a1
    move.l  28(%sp),%a3
    move.l  36(%sp),%a2
    moveq   #0,%d0
    moveq   #15,%d2
    tst.b   35(%sp)
    bne     2f
    .rept 8
    pk2byte (%a2)+, (%a2)+
    pk2byte (%a2)+, (%a2)+
    exg     %a1,%a3
    .endr
    movem.l (%sp)+,%d2-%d3/%a2-%a3
    rts
2:  .rept 8
    pk2byte 3(%a2), 2(%a2)
    pk2byte 1(%a2), (%a2)
    addq.l  #4,%a2
    exg     %a1,%a3
    .endr
    movem.l (%sp)+,%d2-%d3/%a2-%a3
    rts
