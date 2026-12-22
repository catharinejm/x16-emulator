.scope Kernal
;; copied from x16-rom/inc/kernal.inc

    ;
    ; C64 KERNAL API
    ;
    cint                         = $ff81
    ioinit                       = $ff84
    ramtas                       = $ff87
    restor                       = $ff8a
    vector                       = $ff8d
    setmsg                       = $ff90
    second                       = $ff93
    tksa                         = $ff96
    memtop                       = $ff99
    membot                       = $ff9c
    scnkey                       = $ff9f
    settmo                       = $ffa2
    iecin                        = $ffa5
    iecout                       = $ffa8
    untalk                       = $ffab
    unlstn                       = $ffae
    listen                       = $ffb1
    talk                         = $ffb4
    readst                       = $ffb7
    setlfs                       = $ffba
    setnam                       = $ffbd
    open                         = $ffc0
    close                        = $ffc3
    chkin                        = $ffc6
    ckout                        = $ffc9
    clrch                        = $ffcc
    basin                        = $ffcf
    bsout                        = $ffd2
    load                         = $ffd5
    save                         = $ffd8
    settim                       = $ffdb
    rdtim                        = $ffde
    stop                         = $ffe1
    getin                        = $ffe4
    clall                        = $ffe7
    udtim                        = $ffea
    screen                       = $ffed
    plot                         = $fff0
    iobase                       = $fff3

;
; supported C128 additions
;
    close_all                    = $ff4a
    lkupla                       = $ff59
    lkupsa                       = $ff5c
    screen_mode                  = $ff5f ; old name: swapper
    screen_set_charset           = $ff62 ; old name: dlchr
    jsrfar                       = $ff6e
    fetch                        = $ff74
    stash                        = $ff77
    cmpare                       = $ff7a
    primm                        = $ff7d

;
; X16 additions
;
    macptr                       = $ff44
    enter_basic                  = $ff47
    mouse_config                 = $ff68
    mouse_get                    = $ff6b
    mouse_scan                   = $ff71

    joystick_scan                = $ff53
    joystick_get                 = $ff56

    clock_set_date_time          = $ff4d
    clock_get_date_time          = $ff50

    bsave                        = $feba
    mciout                       = $feb1
    extapi                       = $feab
    extapi16                     = $fea8
.endscope

.scope Vect
    cinv   = $0314
    cbinv  = $0316
    nminv  = $0318
    iopen  = $031a
    iclose = $031c
    ichkin = $031e
    ickout = $0320
    iclrch = $0322
    ibasin = $0324
    ibsout = $0326
    istop  = $0328
    igetin = $032a
    iclall = $032c
    iload  = $0330
    isave  = $0332

    iecop   = $0334
    ieabort = $0336
    inirq   = $0338
    inbrk   = $033A
    innmi   = $033C
    incop   = $033E
    inabort = $0340
.endscope

.scope VIA
    base = $9f00
    regb = base + $00
    rega = base + $01
    ddrb = base + $02
    ddra = base + $03
    t1cl = base + $04
    t1ch = base + $05
    t1ll = base + $06
    t1lh = base + $07
    t2l  = base + $08
    t2h  = base + $09
    sr   = base + $0a
    acr  = base + $0b
    pcr  = base + $0c
    ifr  = base + $0d
    ier  = base + $0e
.endscope

.scope Emulator
    base = $9fb0
    debug          = base + $00
    video_log      = base + $01
    kbd_log        = base + $02
    echo_mode      = base + $03
    save_on_exit   = base + $04
    gif_recorder   = base + $05
    wav_recorder   = base + $06
    cmd_keys       = base + $07
    cpu_counter0   = base + $08
    cpu_counter1   = base + $09
    cpu_counter2   = base + $0a
    cpu_counter3   = base + $0b
    ;; no $0c
    keymap_idx     = base + $0d
    detect_1 = base + $0e
    detect_6 = base + $0f

    ;; write aliases
    cpu_counter_reset = cpu_counter0
    user_dbg1         = cpu_counter1
    user_dbg2         = cpu_counter2
    stdout            = cpu_counter3
.endscope
