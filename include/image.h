/* Inline images in window mode (package 21, src/image/): Markdown and Org
   image links, org-download and Org's LaTeX previews (FEATURES.md, "images
   and LaTeX inline (window mode)").  Decoded once by stb_image, or nanosvg for an
   SVG (Linux and Windows alike), into a cache; drawing copies pixel rows, allocating
   nothing. */
#ifndef IMAGE_H
#define IMAGE_H
#include <stddef.h>
#include <stdint.h>
#include "grid.h"
#include "text.h"
struct Syntax;

/* The image at path (PNG, JPEG, SVG) as a number 1..255, 0 if unreadable;
   cached by path, mtime, size and bg.  Scaled down (never up) to fit cols
   x rows cells of cw x ch pixels, laid over bg (0xRRGGBB), padded to whole
   cells.  An SVG is drawn at 7 ch dots per inch (dvisvgm's points are
   TeX's): 10-point text about a cell high, Org's 140 dpi previews at its
   scale 1 on 20-pixel cells, so a formula follows the font size. */
int  image_load(const char *path, int cols, int rows, int cw, int ch, uint32_t bg);
/* image n's size in cells */
void image_size(int n, int *cols, int *rows);
/* image n at row r, column c of g (ATTR_IMAGE cells), its first skip rows
   left out (scrolled above r), clipped to g */
void image_put(Grid *g, int r, int c, int n, int skip);
/* the tile cell x shows, into an XRGB8888 buffer (Wayland shm, 32-bit
   DIB) whose pixel rows are stride pixels apart: one memcpy per pixel row */
void image_draw(uint32_t *px, int stride, const Cell *x);
/* Org's LaTeX preview of tex[0, n) in colour fg (0xRRGGBB), under the
   note's #+LATEX_HEADER lines head: their values one per line, each ending
   in a newline, as Org puts them in the preamble ("" for none).  Returns
   the path of the cached SVG in dir (ltximg-<hash of head, fg and tex>.svg,
   made by latex then dvisvgm; dvipng draws TikZ blank), which image_load
   draws; else NULL: queued for the one latex run that starts when the
   loop next turns, which sets core_changed when done, or given up after
   failing alone. */
const char *image_latex(const char *tex, size_t n, const char *head, uint32_t fg, const char *dir);
/* The window's wallpaper, as WezTerm's window_background_image: the PNG or
   JPEG "wallpaper" in Homeros' config folder (file_stdpath 2), a fifth of
   it laid over bg, at its own size (*iw x *ih pixels, rows *iw apart);
   decoded again only when the file or bg changes, which changes *ver
   (each window compares it with the picture it holds), looked for at
   each call (a window calls it when its size changes).  src: the part that covers a
   w x h window (aspect kept, centred), as x, y, width, height, which the
   window scales to its size.  NULL if there is none. */
const uint32_t *image_wallpaper(int w, int h, uint32_t bg, int *iw, int *ih, int src[4], unsigned *ver);
/* The image line l of t shows below it, as virtual lines (package 4): a
   Markdown image link, an Org link to a .png, .jpg or .jpeg file, or an
   Org LaTeX fragment (image_latex into ltximg/ beside the file); relative
   paths from path's directory, the file type from path (syntax_filetype),
   code blocks skipped through s.  Its number for image_put (image_size
   gives its rows), fit to cols x rows cells of cw x ch pixels; 0 when the
   line has none, cw is 0 (the terminal: the link text stays), the file
   does not decode, or the fragment is still rendering (core_changed is set
   when it is done).  Cached by the line's bytes and the box, so an edit
   needs no hook and a frame does no stat() after the first. */
int image_line(const Text *t, struct Syntax *s, const char *path, size_t l, int cols, int rows, int cw, int ch, uint32_t fg, uint32_t bg);
#endif
