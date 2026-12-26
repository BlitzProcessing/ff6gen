    .text
    .align  2
    .globl  tilelz_unpack
tilelz_unpack:
    movem.l 4(sp), a0-a1
    move.l  12(sp), d0
    movem.l a2-a6, -(sp)
    movea.l d0, a3
    movea.l d0, a5
    adda.l  #0x8000, a5
    move.w  (a0)+, d0
    movea.l a0, a4
    adda.w  d0, a0
    lea     table(pc), a6
    moveq   #-1, d1
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a6,d0.w), d0
    jmp     (a6,d0.w)
table:
    .word   t0-table, t1-table, t2-table, t3-table, t4-table, t5-table, t6-table, t7-table
    .word   t8-table, t9-table, t10-table, t11-table, t12-table, t13-table, t14-table, t15-table
    .word   t16-table, t17-table, t18-table, t19-table, t20-table, t21-table, t22-table, t23-table
    .word   t24-table, t25-table, t26-table, t27-table, t28-table, t29-table, t30-table, t31-table
    .word   t32-table, t33-table, t34-table, t35-table, t36-table, t37-table, t38-table, t39-table
    .word   t40-table, t41-table, t42-table, t43-table, t44-table, t45-table, t46-table, t47-table
    .word   t48-table, t49-table, t50-table, t51-table, t52-table, t53-table, t54-table, t55-table
    .word   t56-table, t57-table, t58-table, t59-table, t60-table, t61-table, t62-table, t63-table
    .word   t64-table, t65-table, t66-table, t67-table, t68-table, t69-table, t70-table, t71-table
    .word   t72-table, t73-table, t74-table, t75-table, t76-table, t77-table, t78-table, t79-table
    .word   t80-table, t81-table, t82-table, t83-table, t84-table, t85-table, t86-table, t87-table
    .word   t88-table, t89-table, t90-table, t91-table, t92-table, t93-table, t94-table, t95-table
    .word   t96-table, t97-table, t98-table, t99-table, t100-table, t101-table, t102-table, t103-table
    .word   t104-table, t105-table, t106-table, t107-table, t108-table, t109-table, t110-table, t111-table
    .word   t112-table, t113-table, t114-table, t115-table, t116-table, t117-table, t118-table, t119-table
    .word   t120-table, t121-table, t122-table, t123-table, t124-table, t125-table, t126-table, t127-table
    .word   t128-table, t129-table, t130-table, t131-table, t132-table, t133-table, t134-table, t135-table
    .word   t136-table, t137-table, t138-table, t139-table, t140-table, t141-table, t142-table, t143-table
    .word   t144-table, t145-table, t146-table, t147-table, t148-table, t149-table, t150-table, t151-table
    .word   t152-table, t153-table, t154-table, t155-table, t156-table, t157-table, t158-table, t159-table
    .word   t160-table, t161-table, t162-table, t163-table, t164-table, t165-table, t166-table, t167-table
    .word   t168-table, t169-table, t170-table, t171-table, t172-table, t173-table, t174-table, t175-table
    .word   t176-table, t177-table, t178-table, t179-table, t180-table, t181-table, t182-table, t183-table
    .word   t184-table, t185-table, t186-table, t187-table, t188-table, t189-table, t190-table, t191-table
    .word   t192-table, t193-table, t194-table, t195-table, t196-table, t197-table, t198-table, t199-table
    .word   t200-table, t201-table, t202-table, t203-table, t204-table, t205-table, t206-table, t207-table
    .word   t208-table, t209-table, t210-table, t211-table, t212-table, t213-table, t214-table, t215-table
    .word   t216-table, t217-table, t218-table, t219-table, t220-table, t221-table, t222-table, t223-table
    .word   t224-table, t225-table, t226-table, t227-table, t228-table, t229-table, t230-table, t231-table
    .word   t232-table, t233-table, t234-table, t235-table, t236-table, t237-table, t238-table, t239-table
    .word   t240-table, t241-table, t242-table, t243-table, t244-table, t245-table, t246-table, t247-table
    .word   t248-table, t249-table, t250-table, t251-table, t252-table, t253-table, t254-table, t_end-table
t_end:
    movem.l (sp)+, a2-a6
    rts
long:
    moveq   #0, d0
    move.b  (a0)+, d0
    jmp     copy(pc,d0.w)
copy:
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
copy6:
    move.l  (a2)+, (a1)+
copy5:
    move.l  (a2)+, (a1)+
copy4:
    move.l  (a2)+, (a1)+
copy3:
    move.l  (a2)+, (a1)+
copy2:
    move.l  (a2)+, (a1)+
copy1:
    move.l  (a2)+, (a1)+
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a6,d0.w), d0
    jmp     (a6,d0.w)
rep12:
    move.w  d0, (a1)+
    move.w  d0, (a1)+
    move.w  d0, (a1)+
rep9:
    move.w  d0, (a1)+
    move.w  d0, (a1)+
rep7:
    move.w  d0, (a1)+
rep6:
    move.w  d0, (a1)+
rep5:
    move.w  d0, (a1)+
rep4:
    move.w  d0, (a1)+
rep3:
    move.w  d0, (a1)+
rep2:
    move.w  d0, (a1)+
    move.w  d0, (a1)+
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a6,d0.w), d0
    jmp     (a6,d0.w)
t105:
    move.l  (a4)+, (a1)+
t20:
    move.l  (a4)+, (a1)+
t22:
    move.l  (a4)+, (a1)+
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a6,d0.w), d0
    jmp     (a6,d0.w)
t24:
    move.l  (a4)+, (a1)+
t33:
    move.l  (a4)+, (a1)+
t87:
    move.l  (a4)+, (a1)+
t1:
    move.w  (a4)+, (a1)+
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a6,d0.w), d0
    jmp     (a6,d0.w)
t226:
    move.w  (a4)+, (a1)+
    move.w  (a4)+, (a1)+
t104:
    move.w  (a4)+, (a1)+
t64:
    move.w  (a4)+, (a1)+
t52:
    move.w  (a4)+, (a1)+
t21:
    move.w  (a4)+, (a1)+
t17:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a6,d0.w), d0
    jmp     (a6,d0.w)
t169:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t230:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t147:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t137:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t127:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t78:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t17
t58:
    move.w  (a4)+, (a1)+
t115:
    move.w  (a4)+, (a1)+
t77:
    move.w  (a4)+, (a1)+
t19:
    move.w  (a4)+, (a1)+
t3:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a6,d0.w), d0
    jmp     (a6,d0.w)
t57:
    move.w  (a4)+, (a1)+
t120:
    move.w  (a4)+, (a1)+
t60:
    move.w  (a4)+, (a1)+
t10:
    move.w  (a4)+, (a1)+
t30:
    move.b  (a0)+, (a1)+
    move.b  -2(a1), (a1)+
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a6,d0.w), d0
    jmp     (a6,d0.w)
t94:
    move.w  (a4)+, (a1)+
t139:
    move.w  (a4)+, (a1)+
t54:
    move.w  (a4)+, (a1)+
t119:
    move.w  (a4)+, (a1)+
t23:
    move.b  -2(a1), (a1)+
    move.b  (a0)+, (a1)+
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a6,d0.w), d0
    jmp     (a6,d0.w)
t150:
    move.w  (a4)+, (a1)+
t153:
    move.w  (a4)+, (a1)+
t36:
    move.w  (a4)+, (a1)+
t90:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t1
t248:
    move.w  (a4)+, (a1)+
    move.w  (a4)+, (a1)+
t50:
    move.w  (a4)+, (a1)+
    bra.w   t78
t151:
    move.w  (a4)+, (a1)+
t160:
    move.w  (a4)+, (a1)+
t63:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t22
t141:
    move.w  (a4)+, (a1)+
t212:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t87
t108:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t20
t204:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    move.w  (a4)+, (a1)+
t29:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t21
t238:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t212
t234:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t36
t210:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t50
t253:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t29
t217:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t138:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t96:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t90
t129:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
    bra.w   t87
t186:
    move.b  (a0)+, (a1)+
    move.b  -2(a1), (a1)+
    bra.w   t87
t158:
    move.b  -2(a1), (a1)+
    move.b  (a0)+, (a1)+
    bra.w   t87
t171:
    move.w  (a4)+, (a1)+
t103:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
    bra.w   t22
t162:
    move.w  (a4)+, (a1)+
t154:
    move.b  (a0)+, (a1)+
    move.b  -2(a1), (a1)+
    bra.w   t22
t178:
    move.w  (a4)+, (a1)+
t168:
    move.w  (a4)+, (a1)+
t18:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
    bra.w   t1
t176:
    move.w  (a4)+, (a1)+
t192:
    move.w  (a4)+, (a1)+
t114:
    move.b  (a0)+, (a1)+
    move.b  -2(a1), (a1)+
    bra.w   t1
t181:
    move.w  (a4)+, (a1)+
t106:
    move.w  (a4)+, (a1)+
t35:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t3
t211:
    move.w  (a4)+, (a1)+
t135:
    move.w  (a4)+, (a1)+
t59:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t23
t235:
    move.w  (a4)+, (a1)+
t122:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t19
t99:
    move.w  (a4)+, (a1)+
    bra.w   t96
t124:
    move.w  (a4)+, (a1)+
    bra.w   t127
t175:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t77
t233:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t60
t237:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t54
t101:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t52
t86:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t63
t240:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t110:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t51:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t30
t239:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t125:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t59
t197:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
t109:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
    bra.w   t3
t112:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
    bra.w   t19
t254:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
    bra.w   t10
t250:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
    bra.w   t119
t128:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
    bra.w   t35
t126:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
    bra.w   t90
t246:
    move.b  (a0)+, (a1)+
    move.b  -2(a1), (a1)+
t223:
    move.b  (a0)+, (a1)+
    move.b  -2(a1), (a1)+
    bra.w   t30
t216:
    move.b  (a0)+, (a1)+
    move.b  -2(a1), (a1)+
    bra.w   t119
t174:
    move.b  (a0)+, (a1)+
    move.b  -2(a1), (a1)+
    bra.w   t21
t202:
    move.b  (a0)+, (a1)+
    move.b  -2(a1), (a1)+
    bra.w   t51
t199:
    move.b  (a0)+, (a1)+
    move.b  -2(a1), (a1)+
    bra.w   t90
t213:
    move.b  (a0)+, (a1)+
    move.b  -2(a1), (a1)+
    bra.w   t78
t245:
    move.b  -2(a1), (a1)+
    move.b  (a0)+, (a1)+
t167:
    move.b  -2(a1), (a1)+
    move.b  (a0)+, (a1)+
    bra.w   t23
t188:
    move.b  -2(a1), (a1)+
    move.b  (a0)+, (a1)+
    bra.w   t119
t46:
    move.b  -2(a1), (a1)+
    move.b  (a0)+, (a1)+
    bra.w   t22
t195:
    move.b  -2(a1), (a1)+
    move.b  (a0)+, (a1)+
    bra.w   t21
t243:
    move.b  -2(a1), (a1)+
    move.b  (a0)+, (a1)+
    bra.w   t59
t200:
    move.b  -2(a1), (a1)+
    move.b  (a0)+, (a1)+
    bra.w   t90
t251:
    move.b  -2(a1), (a1)+
    move.b  (a0)+, (a1)+
    bra.w   t78
t75:
    move.w  (a4)+, (a1)+
    bra.w   t109
t102:
    move.w  (a4)+, (a1)+
t92:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
    bra.w   t17
t89:
    move.w  (a4)+, (a1)+
    bra.w   t223
t214:
    move.w  (a4)+, (a1)+
t159:
    move.b  (a0)+, (a1)+
    move.b  -2(a1), (a1)+
    bra.w   t23
t136:
    move.w  (a4)+, (a1)+
t145:
    move.b  (a0)+, (a1)+
    move.b  -2(a1), (a1)+
    bra.w   t17
t229:
    move.w  (a4)+, (a1)+
t157:
    move.b  -2(a1), (a1)+
    move.b  (a0)+, (a1)+
    bra.w   t30
t142:
    move.w  (a4)+, (a1)+
    bra.w   t167
t48:
    move.w  (a4)+, (a1)+
t88:
    move.b  -2(a1), (a1)+
    move.b  (a0)+, (a1)+
    bra.w   t1
t185:
    move.w  (a4)+, (a1)+
t149:
    move.b  -2(a1), (a1)+
    move.b  (a0)+, (a1)+
    bra.w   t17
t42:
    move.w  (a4)+, (a1)+
    bra.w   t51
t148:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t109
t152:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t92
t232:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t223
t201:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t114
t180:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t145
t252:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t167
t209:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t88
t206:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t149
t55:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t10
t66:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t119
t25:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t35
t242:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
t225:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
t7:
    move.w  (a4)+, d0
    lea     (a5,d0.w), a2
    move.l  (a2)+, (a1)+
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a6,d0.w), d0
    jmp     (a6,d0.w)
t40:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
    bra.w   t30
t28:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
    bra.w   t23
t241:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
t71:
    move.w  (a4)+, (a1)+
    bra.w   t7
t193:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
t84:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t7
t205:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
t26:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t8:
    move.b  (a0)+, d1
    lea     (a1,d1.w), a2
    move.l  (a2)+, (a1)+
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a6,d0.w), d0
    jmp     (a6,d0.w)
t67:
    move.b  (a0)+, (a1)+
    move.b  -2(a1), (a1)+
    bra.w   t3
t61:
    move.b  -2(a1), (a1)+
    move.b  (a0)+, (a1)+
    bra.w   t3
t165:
    move.w  (a4)+, (a1)+
    bra.w   t225
t31:
    move.w  (a4)+, (a1)+
    bra.w   t71
t249:
    move.w  (a4)+, (a1)+
t194:
    move.w  (a4)+, (a1)+
t15:
    move.w  (a4)+, d0
    lea     (a5,d0.w), a2
    move.w  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a6,d0.w), d0
    jmp     (a6,d0.w)
t227:
    move.w  (a4)+, (a1)+
t224:
    move.w  (a4)+, (a1)+
t13:
    move.w  (a4)+, d0
    lea     (a5,d0.w), a2
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a6,d0.w), d0
    jmp     (a6,d0.w)
t107:
    move.w  (a4)+, (a1)+
t111:
    move.w  (a4)+, (a1)+
t38:
    move.w  (a4)+, d0
    lea     (a1,d0.w), a2
    move.l  (a2)+, (a1)+
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a6,d0.w), d0
    jmp     (a6,d0.w)
t72:
    move.w  (a4)+, (a1)+
t70:
    move.w  (a4)+, (a1)+
    bra.w   t8
t161:
    move.w  (a4)+, (a1)+
t179:
    move.w  (a4)+, (a1)+
t5:
    move.b  (a0)+, d1
    lea     (a1,d1.w), a2
    move.w  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a6,d0.w), d0
    jmp     (a6,d0.w)
t177:
    move.w  (a4)+, (a1)+
t73:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t41:
    move.w  -2(a1), d0
    bra.w   rep3
t198:
    move.w  (a4)+, (a1)+
t56:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t12:
    move.w  -2(a1), d0
    bra.w   rep7
t131:
    move.w  (a4)+, (a1)+
    bra.w   t84
t173:
    move.w  (a4)+, (a1)+
t80:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t38
t113:
    move.w  (a4)+, (a1)+
    bra.w   t26
t221:
    move.w  (a4)+, (a1)+
t49:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t5
t207:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t225
t163:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t121:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
    bra.w   t8
t140:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t71
t190:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t111
t81:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t70
t219:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t179
t191:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t74:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t16:
    move.w  -2(a1), d0
    bra.w   rep2
t172:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t73
t222:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t56
t68:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t84
t203:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t98:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t15
t95:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t80
t218:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t91:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t53:
    move.w  (a4)+, d0
    lea     (a1,d0.w), a2
    move.w  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a6,d0.w), d0
    jmp     (a6,d0.w)
t6:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t26
t45:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t49
t189:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t144:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t11:
    move.b  (a0)+, d1
    lea     (a1,d1.w), a2
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a6,d0.w), d0
    jmp     (a6,d0.w)
t228:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t85:
    move.b  (a0)+, d1
    lea     (a1,d1.w), a2
    bra.w   copy3
t118:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
    move.w  -2(a1), d0
    bra.w   rep2
t215:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
    move.w  -2(a1), d0
    bra.w   rep7
t184:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
    bra.w   t15
t236:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
    bra.w   t13
t170:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
    bra.w   t38
t156:
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a3,d0.w), (a1)+
    bra.w   t5
t143:
    move.b  (a0)+, (a1)+
    move.b  -2(a1), (a1)+
    bra.w   t7
t116:
    move.b  (a0)+, (a1)+
    move.b  -2(a1), (a1)+
    bra.w   t8
t164:
    move.b  -2(a1), (a1)+
    move.b  (a0)+, (a1)+
    bra.w   t7
t244:
    move.b  -2(a1), (a1)+
    move.b  (a0)+, (a1)+
    bra.w   t38
t100:
    move.b  -2(a1), (a1)+
    move.b  (a0)+, (a1)+
    bra.w   t8
t130:
    move.w  (a4)+, (a1)+
    move.w  -2(a1), d0
    bra.w   rep2
t133:
    move.w  (a4)+, (a1)+
t14:
    move.w  (a4)+, d0
    lea     (a5,d0.w), a2
    move.w  (a2)+, (a1)+
    bra.w   copy2
t182:
    move.w  (a4)+, (a1)+
t44:
    move.w  (a4)+, d0
    lea     (a5,d0.w), a2
    move.w  (a2)+, (a1)+
    bra.w   copy3
t196:
    move.w  (a4)+, (a1)+
t2:
    move.w  (a4)+, d0
    lea     (a5,d0.w), a2
    bra.w   copy4
t123:
    move.w  (a4)+, (a1)+
t0:
    move.w  (a4)+, d0
    lea     (a5,d0.w), a2
    bra.w   long
t117:
    move.w  (a4)+, (a1)+
    bra.w   t53
t220:
    move.w  (a4)+, (a1)+
t62:
    move.b  (a0)+, d1
    lea     (a1,d1.w), a2
    move.w  (a2)+, (a1)+
    bra.w   copy2
t69:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t97:
    move.w  -2(a1), d0
    bra.w   rep4
t82:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t134:
    move.w  -2(a1), d0
    bra.w   rep5
t93:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    bra.w   t13
t183:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    move.w  (a4)+, d0
    lea     (a5,d0.w), a2
    move.w  (a2)+, (a1)+
    bra.w   copy2
t208:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    move.w  (a4)+, d0
    lea     (a5,d0.w), a2
    move.w  (a2)+, (a1)+
    bra.w   copy3
t247:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    move.w  (a4)+, d0
    lea     (a5,d0.w), a2
    bra.w   copy4
t166:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    move.w  (a4)+, d0
    lea     (a5,d0.w), a2
    bra.w   long
t155:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
t37:
    move.w  (a4)+, d0
    lea     (a1,d0.w), a2
    move.l  (a2)+, (a1)+
    move.l  (a2)+, (a1)+
    moveq   #0, d0
    move.b  (a0)+, d0
    add.w   d0, d0
    move.w  (a6,d0.w), d0
    jmp     (a6,d0.w)
t146:
    move.b  (a0)+, d1
    move.w  (a1,d1.w), (a1)+
    move.b  (a0)+, d1
    lea     (a1,d1.w), a2
    move.w  (a2)+, (a1)+
    bra.w   copy2
t9:
    move.w  -2(a1), d0
    bra.w   rep12
t79:
    move.w  -2(a1), d0
    bra.w   rep6
t83:
    move.w  -2(a1), d0
    bra.w   rep9
t231:
    move.w  (a4)+, d0
    lea     (a5,d0.w), a2
    bra.w   copy5
t187:
    move.w  (a4)+, d0
    lea     (a5,d0.w), a2
    move.w  (a2)+, (a1)+
    bra.w   copy5
t76:
    move.w  (a4)+, d0
    lea     (a5,d0.w), a2
    bra.w   copy6
t4:
    move.w  (a4)+, d0
    lea     (a5,d0.w), a2
    bra.w   copy3
t34:
    move.w  (a4)+, d0
    lea     (a5,d0.w), a2
    move.w  (a2)+, (a1)+
    bra.w   copy4
t39:
    move.w  (a4)+, d0
    lea     (a1,d0.w), a2
    move.w  (a2)+, (a1)+
    bra.w   copy2
t47:
    move.w  (a4)+, d0
    lea     (a1,d0.w), a2
    bra.w   copy3
t32:
    move.w  (a4)+, d0
    lea     (a1,d0.w), a2
    bra.w   copy4
t65:
    move.w  (a4)+, d0
    lea     (a1,d0.w), a2
    bra.w   long
t132:
    move.b  (a0)+, d1
    lea     (a1,d1.w), a2
    move.w  (a2)+, (a1)+
    bra.w   copy3
t27:
    move.b  (a0)+, d1
    lea     (a1,d1.w), a2
    bra.w   copy4
t43:
    move.b  (a0)+, d1
    lea     (a1,d1.w), a2
    bra.w   long
