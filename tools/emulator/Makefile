# Host-side animation emulator. Independent of the firmware Makefile:
# host compiler, host libs, no linker script. `make -C tools/emulator`.

CC      ?= cc
CFLAGS  ?= -std=c11 -Wall -Wextra -O2 -g
CPPFLAGS = -DEMU \
           -Iinclude \
           -I../../src
LDLIBS   = -lncurses

BIN     = build/emu
BUILD   = build

OBJ = $(BUILD)/main.o \
      $(BUILD)/render.o \
      $(BUILD)/patterns.o \
      $(BUILD)/shim.o \
      $(BUILD)/bmlist.o

all: $(BIN)

$(BIN): $(OBJ)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(CPPFLAGS) -o $@ $(OBJ) $(LDLIBS)

$(BUILD)/%.o: %.c
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $<

# The shared bm_new()/bmlist: compiled from the firmware tree, not copied.
$(BUILD)/bmlist.o: ../../src/bmlist.c ../../src/bmlist.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $<

clean:
	rm -rf $(BUILD)

.PHONY: all clean
