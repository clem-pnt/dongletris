/* Juste après le correctif Realtek (fin 0x801115fc) et ses 6 octets de config. */
ENTRY(entree)
SECTIONS {
    . = 0x80111610;
    .image 0x80111610 : { *(.entree) *(.text*) *(.rodata*) *(.data*) . = ALIGN(4); }
    /* 16 octets : version et config que le noyau ajoute après l'image */
    . = . + 16;
    .garde (NOLOAD) : { *(.garde) . = ALIGN(4); }
    .bss (NOLOAD) : { zero_debut = .; *(.bss*) *(COMMON) . = ALIGN(4); fin = .; }
    ASSERT(fin <= 0x80113f00, "trop gros")
    /DISCARD/ : { *(.reginfo) *(.MIPS.*) *(.pdr) *(.comment) *(.gnu.attributes) *(.note*) }
}
