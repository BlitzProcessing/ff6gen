    .text

.macro GETBIT
    add.b   %d3,%d3
    bne.s   1f
    move.b  (%a0)+,%d3
    addx.b  %d3,%d3
1:
.endm

.macro GAMMA
    moveq   #1,%d2
2:  GETBIT
    addx.w  %d2,%d2
    GETBIT
    bcs.s   2b
.endm

    .globl aplib_fast
    .align 2
aplib_fast:
    movem.l 4(%sp),%a0-%a1
    movem.l %d2-%d5/%a2-%a3/%a6,-(%sp)
    move.l  %a1,%a6
    lea     .Lcopy_end(%pc),%a3
    moveq   #-128,%d3
    moveq   #0,%d4
    moveq   #0,%d2

.Lcopy_byte:
    move.b  (%a0)+,(%a1)+
.Lnext_init:
    moveq   #2,%d1
.Lnext:
    GETBIT
    bcc     .Lcopy_byte
    GETBIT
    bcc     .Lcode_pair
    moveq   #0,%d0
    GETBIT
    bcc     .Lshort_match
    GETBIT
    addx.b  %d0,%d0
    GETBIT
    addx.b  %d0,%d0
    GETBIT
    addx.b  %d0,%d0
    GETBIT
    addx.b  %d0,%d0
    tst.b   %d0
    beq     .Lwrite_byte
    move.l  %a1,%a2
    suba.l  %d0,%a2
    move.b  (%a2),%d0
.Lwrite_byte:
    move.b  %d0,(%a1)+
    bra     .Lnext_init

.Lshort_match:
    moveq   #3,%d2
    move.b  (%a0)+,%d0
    lsr.b   #1,%d0
    beq     .Lend
    bcs     .Lnew_lastpos
    moveq   #2,%d2
    bra     .Lnew_lastpos

.Lcode_pair:
    GAMMA
    sub.w   %d1,%d2
    bne     .Lnormal_pair
    move.l  %d4,%d0
    GAMMA
    bra     .Lcopy_pair
.Lnormal_pair:
    subq.w  #1,%d2
    lsl.w   #8,%d2
    move.b  (%a0)+,%d2
    moveq   #0,%d0
    move.w  %d2,%d0
    GAMMA
    cmp.w   #32000,%d0
    bcc     .Ladd2
    cmp.w   #1280,%d0
    bcc     .Ladd1
    cmp.w   #128,%d0
    bcc     .Lnew_lastpos
.Ladd2:
    addq.w  #1,%d2
.Ladd1:
    addq.w  #1,%d2
.Lnew_lastpos:
    move.l  %d0,%d4
.Lcopy_pair:
    move.l  %a1,%a2
    suba.l  %d0,%a2
    cmp.w   #63,%d2
    bhi     .Llong
    add.w   %d2,%d2
    neg.w   %d2
    jmp     0(%a3,%d2.w)
.Llong:
    move.w  %d2,%d5
    lsr.w   #4,%d5
    subq.w  #1,%d5
.Lblock:
    .rept 16
    move.b  (%a2)+,(%a1)+
    .endr
    dbf     %d5,.Lblock
    and.w   #15,%d2
    add.w   %d2,%d2
    neg.w   %d2
    jmp     0(%a3,%d2.w)
    .rept 63
    move.b  (%a2)+,(%a1)+
    .endr
.Lcopy_end:
    moveq   #1,%d1
    bra     .Lnext

.Lend:
    move.l  %a1,%d0
    sub.l   %a6,%d0
    movem.l (%sp)+,%d2-%d5/%a2-%a3/%a6
    rts
