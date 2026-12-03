# 0 "src/system/poweroff_irx.S"
# 0 "<built-in>"
# 0 "<command-line>"
# 1 "src/system/poweroff_irx.S"
.section .rodata
.balign 16
.globl poweroff_irx
poweroff_irx:
.incbin "/usr/local/ps2dev/ps2sdk/iop/irx/poweroff.irx"
.globl size_poweroff_irx
size_poweroff_irx:
.word . - poweroff_irx
