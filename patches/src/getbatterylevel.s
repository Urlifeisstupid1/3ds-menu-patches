.arm.little
.arm

getBatteryLevel:
    stmfd sp!, {r1-r12,lr}

    mov r5, r0 ; cache # calls

    ; counter and cached value live in r8/r9: the svcs below may overwrite r1-r3
    ldr r0, [r7]
    mov r8, r0, lsl 16
    mov r8, r8, lsr 16 ; r8 = counter
    mov r9, r0, lsr 16 ; r9 = cached value

    cmp r5, 0 ; if cache calls == 0, then force update
    beq getBatteryLevel_update

    add r8, r8, 1 ; counter++
    cmp r8, r5
    movge r8, 0 ; if counter >= cache calls, reset counter

    cmp r8, 0 ; if counter == 0, update
    beq getBatteryLevel_update
    mov r0, r9 ; else return cached value
    b getBatteryLevel_out

getBatteryLevel_update:
    mov r10, 0 ; r10 = mcuhwcHandle
    mrc p15, 0, r0, c13, c0, 3
    add r11, r0, 0x80 ; r11 = thread command buffer

    load r0, GetServiceHandleCommand
    str r0, [r11, 0x00] ; cmdbuff[0] = GetServiceHandleCommand
    load r0, MCUHWCServiceName
    str r0, [r11, 0x04] ; cmdbuff[1] = "mcu:"
    load r0, MCUHWCServiceName + 4
    str r0, [r11, 0x08] ; cmdbuff[2] = ":HWC"
    mov r0, 0x8
    str r0, [r11, 0x0C] ; cmdbuff[3] = 0x8
    mov r0, 1
    str r0, [r11, 0x10] ; cmdbuff[4] = 0x1

    load r0, SrvHandlePtr
    ldr r0, [r0]
    _svc 0x32 ; svcSendSyncRequest(srvHandle)
    cmp r0, 0
    blt getBatteryLevel_fail
    ldr r0, [r11, 0x04] ; result: refused while another program holds mcu::HWC (it allows few sessions)
    cmp r0, 0
    blt getBatteryLevel_fail

    ldr r10, [r11, 0x0C] ; mcuhwcHandle = cmdbuff[3]

    load r0, GetBatteryLevelCommand
    str r0, [r11, 0x00] ; cmdbuff[0] = GetBatteryLevelCommand

    mov r0, r10
    _svc 0x32 ; svcSendSyncRequest(mcuhwcHandle)
    cmp r0, 0
    blt getBatteryLevel_err
    ldr r0, [r11, 0x04] ; result of GetBatteryLevel
    cmp r0, 0
    blt getBatteryLevel_err

    ldrb r6, [r11, 0x08] ; out = cmdbuf[2]

    mov r0, r10
    _svc 0x23 ; svcCloseHandle(mcuhwcHandle)
    mov r0, r6

    b getBatteryLevel_out

getBatteryLevel_err:
    mov r0, r10
    _svc 0x23 ; svcCloseHandle(mcuhwcHandle)
getBatteryLevel_fail:
    ; retry on the next call: 0xFFFF + 1 passes any cache count. Must stay within 16 bits: it shares the word
    ; with the cached value (r5 - 1 was -1 after a forced update, which turned the cache into 0xFFFF: "100%")
    mov r8, 0xFF00
    orr r8, r8, 0xFF
    mov r0, 0 ; no new reading: keep showing the cached one

getBatteryLevel_out:
    cmp r0, 0
    moveq r0, r9

    mov r4, r8
    orr r4, r4, r0, lsl 16 ; save counter and value
    str r4, [r7]

    ldmfd sp!, {r1-r12,pc}

.pool
.align 4
    GetServiceHandleCommand : .word 0x50100
    GetBatteryLevelCommand  : .word 0x50000
    MCUHWCServiceName       : .dcb "mcu::HWC"
    SrvHandlePtr            : .word 0xdead0000 ; "srv:" ptr
