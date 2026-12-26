/* requirements (design/FEATURES.md): F7.1 */
/* The theme's text you read against the editor's background meets WCAG's
   3:1 for interface text (Davy, 2026-12-20: fix the UI audit, which found
   the line numbers at 1.8:1).  Contrast as WCAG 2.2 defines it: relative
   luminance of sRGB, (L1 + 0.05) / (L2 + 0.05). */
#include <math.h>
#include "check.h"
#include "grid.h"

static double lum(const unsigned char c[3])
{
	double s = 0, w[3] = { 0.2126, 0.7152, 0.0722 };
	for (int i = 0; i < 3; i++) {
		double v = c[i] / 255.0;
		s += w[i] * (v <= 0.04045 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4));
	}
	return s;
}

int main(void)
{
	static const unsigned char base[3] = { 30, 30, 46 };   /* catppuccin Mocha's base, the window's background */
	static const int read[] = { FACE_LINE_NR, FACE_CURSOR_LINE_NR, FACE_COMMENT, FACE_NON_TEXT };
	for (size_t i = 0; i < sizeof read / sizeof *read; i++) {
		double a = lum(faces[read[i]].fg), b = lum(base);
		CHECK((a + 0.05) / (b + 0.05) >= 3.0);
	}
	return 0;
}
