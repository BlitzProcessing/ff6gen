    .text
    .align 2
    .globl sheet3_unpack_fast
sheet3_unpack_fast:
    movem.l %d2-%d5/%a2,-(%sp)
    move.l  24(%sp),%a0
    move.l  28(%sp),%a1
    move.l  32(%sp),%a2
    move.l  36(%sp),%d5
    tst.w   %d5
    beq.w   2f
    subq.w  #1,%d5
    moveq   #0,%d0
    moveq   #0,%d1
    moveq   #0,%d2
    moveq   #0,%d3
    moveq   #63,%d4
1:
    .rept 8
    move.b  (%a1)+,%d0
    move.b  %d0,%d3
    and.w   %d4,%d3
    move.b  0(%a0,%d3.w),(%a2)+
    move.b  (%a1)+,%d1
    move.b  %d1,%d3
    and.w   %d4,%d3
    move.b  0(%a0,%d3.w),(%a2)+
    move.b  (%a1)+,%d2
    move.b  %d2,%d3
    and.w   %d4,%d3
    move.b  0(%a0,%d3.w),(%a2)+
    lsr.b   #6,%d0
    lsr.b   #4,%d1
    and.b   #0x0c,%d1
    lsr.b   #2,%d2
    and.b   #0x30,%d2
    or.b    %d1,%d0
    or.b    %d2,%d0
    move.b  0(%a0,%d0.w),(%a2)+
    .endr
    dbra    %d5,1b
2:  movem.l (%sp)+,%d2-%d5/%a2
    rts

    .globl sheet3_compose_fast
sheet3_compose_fast:
    movem.l %d2-%d3/%a2-%a4,-(%sp)
    move.l  24(%sp),%a0
    move.l  28(%sp),%a1
    move.l  32(%sp),%a2
    move.l  %a2,%a3
    moveq   #7,%d3
    moveq   #0,%d0
    moveq   #0,%d1
1:  move.b  (%a3)+,%d0
    lsl.w   #4,%d0
    lea     0(%a1,%d0.w),%a4
    .irp k,0,1,2,3,4,5,6,7
    move.b  \k(%a2),%d1
    move.b  0(%a4,%d1.w),(%a0)+
    .endr
    moveq   #0,%d0
    dbra    %d3,1b
    movem.l (%sp)+,%d2-%d3/%a2-%a4
    rts
