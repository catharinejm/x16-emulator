EMU_ROOT = ../..

SOURCES = ticktests.c
X16SOURCES = $(EMU_ROOT)/src/disasm.c
OBJECTS = $(patsubst %.c,build/%.o,$(SOURCES)) $(patsubst $(EMU_ROOT)/src/%.c,build/%.o,$(X16SOURCES))
INCLUDES = $(wildcard $(EMU_ROOT)/src/cpu/*.h) $(wildcard $(EMU_ROOT)/src/cpu/*.c) $(wildcard $(EMU_ROOT)/src/*.h)
CFLAGS = -I$(EMU_ROOT)/src -std=gnu23 -D_GNU_SOURCE -g -Og -Wall -Wextra -Werror -Wno-unused-parameter -Wno-error=unused-function
EXE = build/ticktests

build/%.o: %.c $(INCLUDES)
	@mkdir -p build/
	gcc $(CFLAGS) -o $@ -c $<

build/%.o: $(EMU_ROOT)/src/%.c
	@mkdir -p build/
	gcc $(CFLAGS) -I./fake_sdl -Wno-discarded-qualifiers -o $@ -c $<

$(EXE): $(OBJECTS)
	gcc $(CFLAGS) -o $@ $(filter %.o,$^)

.PHONY: build
build: $(EXE)

.PHONY: build-asm
build-asm:
	$(MAKE) -C asm

.PHONY: run
run: $(EXE) build-asm
	@./$(EXE) $(ARGS)

.PHONY: clean
clean:
	rm -rfv build/

.PHONY: clean-all
clean-all:
	$(MAKE) -C $(EMU_ROOT) clean
	$(MAKE) -C asm clean
	$(MAKE) clean

.PHONY: debug
debug: $(EXE) build-asm
	gdb $(shell [[ $$TERM = DUMB ]] || echo '-tui') --args $(EXE)

.PHONY: valgrind
valgrind: $(EXE) build-asm
	valgrind --leak-check=full --track-origins=yes $(VGARGS) $<
