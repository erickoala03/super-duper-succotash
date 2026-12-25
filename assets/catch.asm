; CATCH: a CHIP-8 game. Move with 4 and 6 (Q and E, or the arrow keys). Three misses and it's over.
start:  CLS
        LD V5, 0            ; score
        LD V6, 3            ; lives
        LD V4, 28           ; paddle x
        LD VA, 31           ; paddle y
        LD I, paddle
        DRW V4, VA, 1
        CALL score
newball: RND V2, 0x3F       ; ball x, 0..63
        SNE V2, 63
        LD V2, 62
        LD V3, 7            ; ball y
        LD I, ball
        DRW V2, V3, 2
loop:   LD V0, 2            ; wait two 60 Hz ticks
        LD DT, V0
wait:   LD V0, DT
        SE V0, 0
        JP wait
        LD I, paddle        ; erase, move, redraw the paddle
        DRW V4, VA, 1
        LD V0, 4
        SKP V0
        JP right
        SE V4, 0
        ADD V4, 0xFE
right:  LD V0, 6
        SKP V0
        JP drawp
        SE V4, 56
        ADD V4, 2
drawp:  DRW V4, VA, 1
        LD I, ball          ; the ball falls one pixel
        DRW V2, V3, 2
        ADD V3, 1
        SNE V3, 30
        JP landed
        DRW V2, V3, 2
        JP loop
landed: LD V0, V2           ; caught if 0 <= ball - paddle + 1 < 9
        ADD V0, 1
        SUB V0, V4
        LD V1, 9
        SUB V0, V1          ; VF = 1 when there was no borrow, i.e. out of range
        SE VF, 0
        JP miss
        CALL score          ; drawing XORs, so drawing the old score erases it
        ADD V5, 1
        CALL score
        JP newball
miss:   CALL score
        ADD V6, 0xFF
        CALL score
        SE V6, 0
        JP newball
over:   LD V0, K            ; any key restarts
        JP start
score:  LD I, digits
        LD B, V5
        LD V2, [I]          ; V0..V2 = hundreds, tens, ones
        LD VB, 1
        LD VC, 0
        LD F, V1
        DRW VB, VC, 5
        ADD VB, 5
        LD F, V2
        DRW VB, VC, 5
        LD VB, 58
        LD F, V6
        DRW VB, VC, 5
        RET
paddle: DB 0xFF
ball:   DB 0xC0, 0xC0
digits: DB 0, 0, 0
