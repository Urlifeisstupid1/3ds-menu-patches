.arm.little
.create "charger.bin", 0

; On the charger: expire the battery readings that "25% per bar" (icon) and Low battery (lowbat) keep for
; 30 calls. Neither is called while charging, so after unplugging they showed the reading from before it
; plugged in (a red, blinking bar at 7%). Hooked over a nop at 0xEF5AC, in the HOME Menu's charger path
; just before a call: r0-r3 are free. A counter of 0xFFFF passes any cache count (getbatterylevel.s).

.arm
_start:
    ldr r0, [pc, #CachePtr-.-8]
    mvn r1, #0
    strh r1, [r0]                ; icon's counter (the low half of its word)
    strh r1, [r0, #4]            ; lowbat's
    bx lr

.align 4
    CachePtr: .word 0xdead0001   ; icon's cache word, lowbat's follows it

.close
