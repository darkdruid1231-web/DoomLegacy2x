# ZDBSP and UMAPINFO, built as static libraries so their wad.cpp does not
# collide with util/wad.cpp in the flat objs/ directory.

CXX ?= g++
CC ?= gcc

ZDBSP_OBJDIR = zdbsp/objs
UMI_OBJDIR = umapinfo/objs

ZDBSP_SRCS = nodebuild.cpp nodebuild_classify_nosse2.cpp nodebuild_events.cpp \
	nodebuild_extract.cpp nodebuild_gl.cpp nodebuild_utility.cpp processor.cpp \
	processor_udmf.cpp sc_man.cpp wad.cpp blockmapbuilder.cpp view.cpp \
	zdbsp_library_stubs.cpp

ZDBSP_OBJS = $(addprefix $(ZDBSP_OBJDIR)/,$(ZDBSP_SRCS:.cpp=.o))

UMI_SRCS = doom_umi_api.c doom_umi_keywords.c doom_umi_lexer.c doom_umi_parser.c
UMI_OBJS = $(addprefix $(UMI_OBJDIR)/,$(UMI_SRCS:.c=.o))

.PHONY: all
all: libzdbsp.a libumapinfo.a

libzdbsp.a: $(ZDBSP_OBJS)
	ar rcs $@ $^

libumapinfo.a: $(UMI_OBJS)
	ar rcs $@ $^

$(ZDBSP_OBJDIR)/%.o: zdbsp/%.cpp
	@mkdir -p $(ZDBSP_OBJDIR)
	$(CXX) -c -std=c++11 -DDISABLE_SSE -DNO_MAP_VIEWER -Izdbsp $< -o $@

$(UMI_OBJDIR)/%.o: umapinfo/%.c
	@mkdir -p $(UMI_OBJDIR)
	$(CC) -c -std=c99 -D_GNU_SOURCE -DENABLE_UMAPINFO=1 -DUMI_MEMORY_ALLOC=1 -include strings.h -Iumapinfo $< -o $@
