# Package 21: stb_image (PNG, JPEG), stb_image_resize and nanosvg (SVG:
# LaTeX previews) from the distribution (libstb-dev, libnanosvg-dev),
# compiled outside our warnings and sanitizers:
# third-party code.  image.c decodes from memory (file_load).
# build/win/stb.o is the Windows twin, for src/win/check.sh.
STB = /usr/include/stb
NSVG = /usr/include/nanosvg
STB_DEFS = -DSTB_IMAGE_IMPLEMENTATION -DSTBI_ONLY_PNG -DSTBI_ONLY_JPEG -DSTBI_NO_STDIO \
  -DSTB_IMAGE_RESIZE_IMPLEMENTATION -DNANOSVG_IMPLEMENTATION -DNANOSVGRAST_IMPLEMENTATION
CPPFLAGS += -I$(STB) -I$(NSVG)
OBJS += build/image/stb.o

build/image/stb.o build/win/stb.o: src/image/build.mk
	@mkdir -p $(@D)
	printf '#include "stb_image.h"\n#include "stb_image_resize.h"\n#include <stdio.h>\n#include <string.h>\n#include <math.h>\n#include "nanosvg.h"\n#include "nanosvgrast.h"\n' | \
	  $(if $(findstring win,$@),zig cc -target x86_64-windows-gnu,$(CC)) -O2 -x c -c -I$(STB) -I$(NSVG) $(STB_DEFS) -o $@ -
