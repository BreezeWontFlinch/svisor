ENTRY(_start)

SECTIONS {
    . = 0x69000;
    _kernel_start = .;

    .text : {
        KEEP(out/amd64/start.asm.o(.text))
        *(.text .text.*)
    }

    .rodata : {
        *(.rodata .rodata.*)
    }

    .data : {
        *(.data .data.*)
    }

    .bss : {
        *(.bss .bss.*)
    }

    _kernel_end = .;
}