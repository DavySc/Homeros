#include <stdio.h>
#include <stdlib.h>
#include "grid.h"
#include "image.h"
int core_dummy;
int main(int argc, char **argv)
{
	int cw = atoi(argv[1]), ch = atoi(argv[2]);
	for (int a = 3; a < argc; a++) {
		int n = image_load(argv[a], 150, 40, cw, ch, 0x1e1e2e), cols = 0, rows = 0;
		if (!n) { printf("%s: unreadable\n", argv[a]); continue; }
		image_size(n, &cols, &rows);
		Grid g = {0};
		grid_resize(&g, rows, cols);
		image_put(&g, 0, 0, n, 0);
		int W = cols * cw, H = rows * ch;
		uint32_t *px = calloc((size_t)W * H, 4);
		for (int y = 0; y < rows; y++) for (int x = 0; x < cols; x++)
			if (g.c[y * cols + x].attr == ATTR_IMAGE) image_draw(px + y * ch * W + x * cw, W, &g.c[y * cols + x]);
		char f[4096]; snprintf(f, sizeof f, "%s.ppm", argv[a]);
		FILE *o = fopen(f, "wb"); fprintf(o, "P6 %d %d 255\n", W, H);
		long ink = 0;
		for (int i = 0; i < W * H; i++) { unsigned char c[3] = { px[i] >> 16, px[i] >> 8, px[i] }; fwrite(c, 1, 3, o); ink += (px[i] & 0xffffff) != 0x1e1e2e; }
		fclose(o);
		printf("%s: %dx%d cells, %ld of %d pixels inked\n", argv[a], cols, rows, ink, W * H);
	}
}
