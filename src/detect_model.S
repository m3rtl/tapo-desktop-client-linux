/* The network files, converted by the NanoDet authors for ncnn. build.sh passes the paths. */
    .section .rodata
    .global g_detect_param, g_detect_bin
    .balign 64
g_detect_param:
    .incbin DETECT_PARAM
    .byte 0
    .balign 64
g_detect_bin:
    .incbin DETECT_BIN
    .byte 0
    .section .note.GNU-stack,"",@progbits
