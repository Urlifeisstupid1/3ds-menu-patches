.arm.little
.create "lowbat.bin", 0

; Low battery in red. Hooked over "ldr r0, [r4, #0x88]" at 0xEF614 (US 0xEF328), where the HOME Menu sets the battery
; animation's frame when not on the charger. The one bar gets P_BatF_00's
; konst colour 5 (the low colour) in red at 5% or less (the MCU's reading, as the % shows it, so the same with
; either battery icon setting; the HOME Menu's levels 0-1 when there is no reading), else orange back. The colour is
; set the way the HOME Menu's animations set it: FindPane, the pane's material 0, SetColorElement. (A red
; frame added to the animation stayed orange on a console.)

.macro load, reg, func
    ldr reg, [pc, #func-.-8]
.endmacro
.macro _svc, num
    .word 0xEF000000 + num
.endmacro

.arm
_start:
    push {r0-r7, r12, lr}
    cmp r5, 1                    ; forced update (after suspend/sleep): read now
    moveq r0, 0
    movne r0, 10                 ; otherwise every 10 calls (it is called once a second), as the % text
    load r7, BatteryCachePtr
    bl getBatteryLevel
    ldrb r6, [r4, #0xbb]         ; no reading: the HOME Menu's levels 0-1 (the blinking bar)
    cmp r0, 0
    beq gotlow
    cmp r0, 5
    movls r6, 1                  ; 1-5%
    movhi r6, 0
gotlow:
    ldr r0, [r4, #0x70]          ; the battery's layout
    add r1, pc, #Name-.-8
    ldr r2, =0xdead0002            ; FindPane(layout, name)
    blx r2
    cmp r0, #0
    beq done
    ldr r1, [r0]
    ldr r2, [r1, #0x28]          ; pane->GetMaterial(0)
    mov r1, #0
    blx r2
    movs r5, r0
    beq done
    cmp r6, #0
    addne r7, pc, #Red-.-8
    addeq r7, pc, #Orange-.-8
    mov r6, #0
next:
    mov r0, r5
    add r1, r6, #24              ; konst 5: 4 + 4 * 5 + channel
    ldrb r2, [r7, r6]
    ldr r12, =0xdead0003           ; SetColorElement(material, target, value)
    blx r12
    add r6, r6, #1
    cmp r6, #3
    blt next
done:
    pop {r0-r7, r12, lr}
    ldr r0, [r4, #0x88]          ; restore overwritten instruction
    bx lr

Red:    .byte 0xE8, 0x46, 0x3C, 0
Orange: .byte 0xF5, 0x7D, 0x41, 0
Name:   .asciiz "P_BatF_00"
.align 4
.pool

.include "src/getbatterylevel.s", 0

.align 4
    BatteryCachePtr         : .word 0xdead0001 ; free addr in data section

.close
