.arm.little
.create "hour12.bin", 0
.arm
; Called from the %H and %I cases of the Home Menu date formatter: turns the 0-23 hour into 1-12.
_start:
    ldrsb r3, [r6, 7] ; restore overwritten instruction (r3 = hour 0-23)
    cmp r3, 12
    subgt r3, r3, 12
    cmp r3, 0
    moveq r3, 12
    bx lr
.close
