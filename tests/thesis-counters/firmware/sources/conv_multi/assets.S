.section .rodata.thesis_assets,"a",@progbits
.balign 64
.global th_source
th_source:
.incbin "sources/conv_multi/source.bin"
.balign 64
.global th_weights
th_weights:
.incbin "sources/conv_multi/weights.bin"
.balign 64
.global th_bias
th_bias:
.incbin "sources/conv_multi/bias.bin"
.balign 64
.global th_reference
th_reference:
.incbin "sources/conv_multi/reference.bin"
.balign 64
.global th_lut
th_lut:
.incbin "sources/conv_multi/lut.bin"
