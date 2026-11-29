.section .rodata.thesis_assets,"a",@progbits
.balign 64
.global th_source
th_source:
.incbin "sources/conv_small/source.bin"
.balign 64
.global th_weights
th_weights:
.incbin "sources/conv_small/weights.bin"
.balign 64
.global th_bias
th_bias:
.incbin "sources/conv_small/bias.bin"
.balign 64
.global th_reference
th_reference:
.incbin "sources/conv_small/reference.bin"
.balign 64
.global th_lut
th_lut:
.incbin "sources/conv_small/lut.bin"
