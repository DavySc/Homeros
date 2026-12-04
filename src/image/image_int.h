/* What the image package's files share (src/image only) */
#ifndef IMAGE_INT_H
#define IMAGE_INT_H
#include <stddef.h>
/* latex.c's: FNV-1a over p[0, n) from h */
unsigned long long image_fnv(unsigned long long h, const void *p, size_t n);
/* latex.c's: batches ended; line.c asks its misses again after one */
extern unsigned image_latex_ends;
/* image.c's: the generation of image n's slot, which a reused slot changes */
unsigned char image_gen(int n);
#endif
