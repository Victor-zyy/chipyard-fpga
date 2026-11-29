.section .rodata.thesis_assets,"a",@progbits
.balign 64
.global th_source
th_source:
.incbin "sources/c2f80_consumer/source.bin"
.balign 64
.global th_weights
th_weights:
.incbin "sources/c2f80_consumer/weights.bin"
.balign 64
.global th_bias
th_bias:
.incbin "sources/c2f80_consumer/bias.bin"
.balign 64
.global th_reference
th_reference:
.incbin "sources/c2f80_consumer/reference.bin"
.balign 64
.global th_lut
th_lut:
.incbin "sources/c2f80_consumer/lut.bin"
.balign 64
.global th_shadow0
th_shadow0:
.incbin "sources/c2f80_consumer/shadow0.bin"
.balign 64
.global th_shadow1
th_shadow1:
.incbin "sources/c2f80_consumer/shadow1.bin"
