/* PDB or DWARF to RDI: the debugger reads only RDI (rdi.h), so each module's debug info is converted once.
   What is written, and why it differs from RAD's own conversion where it does, is in conv.c and dwconv.c. */
#ifndef DBG_CONV_H
#define DBG_CONV_H
#include <stdint.h>
/* The RDI file for a PDB, in a block the caller frees, its size in *n; null when the PDB holds
   no debug info. */
uint8_t *rdi_from_pdb(const void *pdb, uint64_t size, uint64_t *n);
/* The same for an ELF file's own DWARF */
uint8_t *rdi_from_dwarf(const void *elf, uint64_t size, uint64_t *n);
#endif
