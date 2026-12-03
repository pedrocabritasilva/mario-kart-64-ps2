.section .rodata
.balign 16
.globl poweroff_irx
poweroff_irx:
.incbin "/usr/local/ps2dev/ps2sdk/iop/irx/poweroff.irx"
.globl size_poweroff_irx
size_poweroff_irx:
.word . - poweroff_irx
