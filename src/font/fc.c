/* find.h with fontconfig, as foot does with fcft: FcFontSort sorts every
   font for the family asked, trimmed to fonts that add characters; the
   first is the main font.  Not on Windows (dwrite.c). */
#ifndef _WIN32
#include <stddef.h>
#include <fontconfig/fontconfig.h>
#include "find.h"

static FcFontSet *set;
static FcPattern *styled[3];   /* find_style's answers, kept for their file names */

int find_open(const char *family, int px)
{
	find_close();
	if (!FcInit()) return -1;
	FcPattern *p = FcNameParse((const FcChar8 *)family);
	if (!p) return -1;
	FcPatternAddDouble(p, FC_PIXEL_SIZE, px);
	FcConfigSubstitute(NULL, p, FcMatchPattern);
	FcDefaultSubstitute(p);
	FcResult r;
	set = FcFontSort(NULL, p, FcTrue, NULL, &r);
	FcPatternDestroy(p);
	return set && set->nfont > 0 ? set->nfont : -1;
}

void find_close(void)
{
	if (set) FcFontSetDestroy(set);
	set = NULL;
	for (int i = 0; i < 3; i++) {
		if (styled[i]) FcPatternDestroy(styled[i]);
		styled[i] = NULL;
	}
	FcFini();
}

const char *find_file(int i, int *index)
{
	FcChar8 *file;
	*index = 0;
	if (FcPatternGetString(set->fonts[i], FC_FILE, 0, &file) != FcResultMatch) return NULL;
	FcPatternGetInteger(set->fonts[i], FC_INDEX, 0, index);
	return (const char *)file;
}

/* As foot's fcft opens its bold and italic: the main font's family asked
   again with the weight and slant, taken only if the match is that family
   in that style (fontconfig otherwise answers with its nearest font) */
const char *find_style(int style, int *index)
{
	FcChar8 *fam, *file;
	int w = style & 1 ? FC_WEIGHT_BOLD : FC_WEIGHT_REGULAR, sl = style & 2 ? FC_SLANT_ITALIC : FC_SLANT_ROMAN, gw, gs;
	*index = 0;
	if (style < 1 || style > 3 || FcPatternGetString(set->fonts[0], FC_FAMILY, 0, &fam) != FcResultMatch) return NULL;
	if (!styled[style - 1]) {
		FcPattern *p = FcPatternBuild(NULL, FC_FAMILY, FcTypeString, fam, FC_WEIGHT, FcTypeInteger, w, FC_SLANT, FcTypeInteger, sl, (char *)0);
		FcResult r;
		if (!p) return NULL;
		FcConfigSubstitute(NULL, p, FcMatchPattern);
		FcDefaultSubstitute(p);
		styled[style - 1] = FcFontMatch(NULL, p, &r);
		FcPatternDestroy(p);
	}
	FcPattern *m = styled[style - 1];
	FcChar8 *got;
	if (!m || FcPatternGetString(m, FC_FAMILY, 0, &got) != FcResultMatch || FcStrCmpIgnoreCase(got, fam)
	    || FcPatternGetInteger(m, FC_WEIGHT, 0, &gw) != FcResultMatch || (gw >= FC_WEIGHT_DEMIBOLD) != (w == FC_WEIGHT_BOLD)
	    || FcPatternGetInteger(m, FC_SLANT, 0, &gs) != FcResultMatch || (gs != FC_SLANT_ROMAN) != (sl == FC_SLANT_ITALIC)
	    || FcPatternGetString(m, FC_FILE, 0, &file) != FcResultMatch)
		return NULL;
	FcPatternGetInteger(m, FC_INDEX, 0, index);
	return (const char *)file;
}

int find_font(const unsigned *cp, unsigned n, int after, int color)
{
	for (int i = after + 1; i < set->nfont; i++) {
		FcBool c;
		FcCharSet *cs;
		if (color && (FcPatternGetBool(set->fonts[i], FC_COLOR, 0, &c) != FcResultMatch || !c)) continue;
		if (FcPatternGetCharSet(set->fonts[i], FC_CHARSET, 0, &cs) != FcResultMatch) continue;
		unsigned j = 0;
		while (j < n && FcCharSetHasChar(cs, cp[j])) j++;
		if (j == n) return i;
	}
	return -1;
}
#endif
