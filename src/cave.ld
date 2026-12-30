SECTIONS {
    . = 0;
    .cave : { *(.cave) }
    .text : { *(.text*) *(.rodata*) }
    /DISCARD/ : { *(.comment*) *(.eh_frame*) *(.note*) }
}
