OUTPUT_FORMAT(elf32-i386)
ENTRY(_start)

PHDRS
{
    text PT_LOAD FLAGS(5); /* Read and execute. */
    data PT_LOAD FLAGS(6); /* Read and write. */
}

SECTIONS
{
    . = KERNEL_LOAD_ADDRESS;
    __kernel_start = .;

    .text ALIGN(16) :
    {
        KEEP(*(.text.entry))
        *(.text .text.*)
    } :text

    .rodata ALIGN(16) :
    {
        *(.rodata .rodata.*)
    } :text

    .data ALIGN(16) :
    {
        *(.data .data.*)
    } :data

    __bss_start = .;
    .bss ALIGN(16) :
    {
        *(COMMON)
        *(.bss .bss.*)
    } :data
    __bss_end = .;
    __kernel_end = .;

    ASSERT(_start == KERNEL_LOAD_ADDRESS,
           "Kernel entry must match the Stage 2 load address")
    ASSERT(__kernel_end <= 0x80000,
           "Kernel memory image overlaps the protected-mode stack safety region")

    /DISCARD/ :
    {
        *(.comment)
        *(.eh_frame .eh_frame.*)
        *(.note .note.*)
        *(.init_array .init_array.*)
        *(.fini_array .fini_array.*)
        *(.ctors .dtors)
        *(.gcc_except_table .gcc_except_table.*)
    }
}
