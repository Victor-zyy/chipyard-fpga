.section .rodata.thesis_assets,"a",@progbits
.balign 64
.global th_source
th_source:
.incbin "sources/sppf_consumer/source.bin"
.balign 64
.global th_weights
th_weights:
.incbin "sources/sppf_consumer/weights.bin"
.balign 64
.global th_bias
th_bias:
.incbin "sources/sppf_consumer/bias.bin"
.balign 64
.global th_reference
th_reference:
.incbin "sources/sppf_consumer/reference.bin"
.balign 64
.global th_lut
th_lut:
.incbin "sources/sppf_consumer/lut.bin"
.balign 64
.global th_shadow0
th_shadow0:
.incbin "sources/sppf_consumer/shadow0.bin"
.balign 64
.global th_shadow1
th_shadow1:
.incbin "sources/sppf_consumer/shadow1.bin"
