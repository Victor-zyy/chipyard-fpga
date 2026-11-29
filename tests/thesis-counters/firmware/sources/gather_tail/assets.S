.section .rodata.thesis_assets,"a",@progbits
.balign 64
.global th_source
th_source:
.incbin "sources/gather_tail/source.bin"
.balign 64
.global th_weights
th_weights:
.incbin "sources/gather_tail/weights.bin"
.balign 64
.global th_bias
th_bias:
.incbin "sources/gather_tail/bias.bin"
.balign 64
.global th_reference
th_reference:
.incbin "sources/gather_tail/reference.bin"
.balign 64
.global th_lut
th_lut:
.incbin "sources/gather_tail/lut.bin"
.balign 64
.global th_shadow0
th_shadow0:
.incbin "sources/gather_tail/shadow0.bin"
.balign 64
.global th_shadow1
th_shadow1:
.incbin "sources/gather_tail/shadow1.bin"
