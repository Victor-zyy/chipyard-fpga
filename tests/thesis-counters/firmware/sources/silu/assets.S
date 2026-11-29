.section .rodata.thesis_assets,"a",@progbits
.balign 64
.global th_source
th_source:
.incbin "sources/silu/source.bin"
.balign 64
.global th_weights
th_weights:
.incbin "sources/silu/weights.bin"
.balign 64
.global th_bias
th_bias:
.incbin "sources/silu/bias.bin"
.balign 64
.global th_reference
th_reference:
.incbin "sources/silu/reference.bin"
.balign 64
.global th_lut
th_lut:
.incbin "sources/silu/lut.bin"
