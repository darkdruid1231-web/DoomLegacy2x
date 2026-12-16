# util_base sources (shared with the CMake util_base library)

i = ../include

CFLAGS = $(CF) -I$(i)

util_base_objects := $(subst $(objdir),../$(objdir),$(util_base_objects))

objdir := ../$(objdir)


all	: $(util_base_objects)

.PHONY : depend

$(objdir)/%.o	: %.cpp
	$(CC) -c $(CFLAGS) $< -o $@
