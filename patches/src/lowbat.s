.arm.little
.create "lowbat.bin", 0

; Low battery in red. Hooked over "ldr r0, [r4, #0x88]" at 0xEF614, where the HOME Menu sets the battery
; animation's frame when not on the charger. Levels 0-1 (the blinking one bar, [r4+0xBB] set) get P_BatF_00's
; konst colour 5 (the low colour) in red, every other level the HOME Menu's own orange back. The colour is
; set the way the HOME Menu's animations set it: FindPane, the pane's material 0, SetColorElement. (A red
; frame added to the animation stayed orange on a console.)

.arm
_start:
    push {r0-r7, r12, lr}
    ldr r0, [r4, #0x70]          ; the battery's layout
    add r1, pc, #Name-.-8
    ldr r2, =0x229600            ; FindPane(layout, name)
    blx r2
    cmp r0, #0
    beq done
    ldr r1, [r0]
    ldr r2, [r1, #0x28]          ; pane->GetMaterial(0)
    mov r1, #0
    blx r2
    movs r5, r0
    beq done
    ldrb r0, [r4, #0xbb]
    cmp r0, #0
    addne r7, pc, #Red-.-8
    addeq r7, pc, #Orange-.-8
    mov r6, #0
next:
    mov r0, r5
    add r1, r6, #24              ; konst 5: 4 + 4 * 5 + channel
    ldrb r2, [r7, r6]
    ldr r12, =0x209EB4           ; SetColorElement(material, target, value)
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

.close
