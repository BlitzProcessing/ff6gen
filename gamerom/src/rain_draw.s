    .equ R_PX, 0
    .equ R_VS, 4
    .equ R_REST, 8
    .equ R_R, 12
    .equ R_Y, 14
    .equ R_THR, 16
    .equ R_YOFF, 18
    .equ R_DX, 20
    .equ R_LINK, 22
    .equ R_ATTR, 24
    .equ R_WLO, 26
    .equ R_WLEN, 28
    .equ R_SEED, 30

    .text
    .globl rain_draw
    .align 2
rain_draw:
    movem.l %d2-%d7/%a2-%a6,-(%sp)
    move.l  44+4(%sp),%a5
    move.l  R_PX(%a5),%a0
    move.l  R_VS(%a5),%a1
    move.l  R_REST(%a5),%a2
    move.w  R_R(%a5),%d2
    move.w  R_Y(%a5),%d3
    move.w  R_THR(%a5),%d4
    move.w  R_YOFF(%a5),%d5
    move.w  R_DX(%a5),%d6
    move.w  R_LINK(%a5),%d7
    swap    %d7
    move.w  #31,%d7
    move.w  R_ATTR(%a5),%a6
    move.w  R_WLO(%a5),%a4
    move.w  R_WLEN(%a5),%a3
    moveq   #0,%d1

.Lloop:
    cmp.w   %d4,%d3
    bcs.s   .Lnewx
    sub.b   %d6,(%a0)+
.Lxdone:
    add.w   %d2,%d1
    cmp.w   #32,%d1
    bcs.s   .Lskip
    sub.w   #32,%d1
    move.w  %d3,%d0
    add.w   %d5,%d0
    move.w  %d0,(%a1)+
    swap    %d7
    move.w  %d7,(%a1)+
    addq.w  #1,%d7
    swap    %d7
    sub.w   %a4,%d0
    cmp.w   %a3,%d0
    bcs.s   .Lunder
    move.w  %a6,(%a1)+
.Lattr:
    moveq   #0,%d0
    move.b  -1(%a0),%d0
    add.w   #128,%d0
    move.w  %d0,(%a1)
    move.l  %a2,%a1
    addq.l  #8,%a2
.Lskip:
    addq.w  #7,%d3
    cmp.w   #224,%d3
    bcs.s   .Lydone
    sub.w   #224,%d3
.Lydone:
    dbra    %d7,.Lloop
    move.l  %a2,R_REST(%a5)
    movem.l (%sp)+,%d2-%d7/%a2-%a6
    rts

.Lnewx:
    move.w  R_SEED(%a5),%d0
    mulu.w  #25173,%d0
    add.w   #13849,%d0
    move.w  %d0,R_SEED(%a5)
    lsr.w   #8,%d0
    move.b  %d0,(%a0)+
    bra.s   .Lxdone

.Lunder:
    move.w  %a6,%d0
    and.w   #0x7fff,%d0
    move.w  %d0,(%a1)+
    bra.s   .Lattr
