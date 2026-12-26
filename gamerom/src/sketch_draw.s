    .text
    .globl sketch_draw
    .align 2
sketch_draw:
    movem.l %d2-%d7/%a2-%a3,-(%sp)
    move.l  36(%sp),%a3
    move.l  (%a3),%a0
    move.w  18(%a3),%d0
    move.w  %d0,%d1
    lsl.w   #3,%d1
    lea     vdpSpriteCache,%a1
    adda.w  %d1,%a1
    move.w  4(%a3),%d7
    beq     .Lsk_end
    move.w  6(%a3),%d6
    tst.w   16(%a3)
    beq.s   .Lsk_loop
    eori.w  #0x0800,%d6
.Lsk_loop:
    cmp.w   20(%a3),%d0
    bcc     .Lsk_end
    cmpi.w  #64,%d0
    bcc     .Lsk_end
    moveq   #0,%d1
    move.b  2(%a0),%d1
    move.w  %d1,%d2
    lsr.w   #2,%d2
    addq.w  #1,%d2
    lsl.w   #3,%d2
    moveq   #0,%d3
    move.b  (%a0),%d3
    tst.w   16(%a3)
    beq.s   .Lsk_x
    neg.w   %d3
    add.w   8(%a3),%d3
    sub.w   %d2,%d3
.Lsk_x:
    add.w   12(%a3),%d3
    cmpi.w  #256,%d3
    bge.s   .Lsk_next
    neg.w   %d2
    cmp.w   %d2,%d3
    ble.s   .Lsk_next
    moveq   #0,%d4
    move.b  1(%a0),%d4
    add.w   14(%a3),%d4
    cmpi.w  #151,%d4
    bge.s   .Lsk_next
    move.w  %d1,%d2
    andi.w  #3,%d2
    addq.w  #1,%d2
    lsl.w   #3,%d2
    neg.w   %d2
    cmp.w   %d2,%d4
    ble.s   .Lsk_next
    addi.w  #128,%d4
    move.w  %d4,(%a1)+
    move.b  %d1,(%a1)+
    addq.w  #1,%d0
    move.b  %d0,(%a1)+
    moveq   #0,%d5
    move.b  3(%a0),%d5
    add.w   %d6,%d5
    move.w  %d5,(%a1)+
    addi.w  #128,%d3
    move.w  %d3,(%a1)+
.Lsk_next:
    addq.l  #4,%a0
    subq.w  #1,%d7
    bne     .Lsk_loop
.Lsk_end:
    movem.l (%sp)+,%d2-%d7/%a2-%a3
    rts
