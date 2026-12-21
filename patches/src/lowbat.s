.arm.little
.create "lowbat.bin", 0

; Battery levels 0-1 (not plugged in): the HOME Menu sets its battery animation to frame 0, one orange
; bar, and blinks it. Hooked over "strb r7, [r4, 0xbc]" at 0xEF5E8 in that path; s16 is the frame it
; sets next (at 0xEF614). Frame 7, added by gen_patches.py, is frame 0 in red.

.arm
_start:
    strb r7, [r4, 0xbc]  ; restore overwritten instruction
    .word 0xED9F8A00 + (RedFrame - . - 8) / 4  ; vldr s16, RedFrame (as the HOME Menu's own at 0xEF568)
    bx lr

RedFrame: .float 7.0

.close
