.section .rodata.thesis_assets,"a",@progbits
.balign 64
.global th_source
th_source:
.incbin "sources/calibration/source.bin"
.balign 64
.global th_weights
th_weights:
.incbin "sources/calibration/weights.bin"
.balign 64
.global th_bias
th_bias:
.incbin "sources/calibration/bias.bin"
.balign 64
.global th_reference
th_reference:
.incbin "sources/calibration/reference.bin"
.balign 64
.global th_lut
th_lut:
.incbin "sources/calibration/lut.bin"
