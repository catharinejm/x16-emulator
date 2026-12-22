SOURCES = ticktests.c
X16SOURCES = ../../disasm.c
OBJECTS = $(patsubst %.c,build/%.o,$(SOURCES)) $(patsubst ../../%.c,build/%.o,$(X16SOURCES))
INCLUDES = $(wildcard ../*.h) $(wildcard ../*.c) $(wildcard ../../*.h)
CFLAGS = -I../ -std=gnu23 -D_GNU_SOURCE -g -Og -Wall -Wextra -Werror -Wno-unused-parameter -Wno-error=unused-function
EXE = build/ticktests

build/%.o: %.c $(INCLUDES)
	@mkdir -p build/
	gcc $(CFLAGS) -o $@ -c $<

build/%.o: ../../%.c
	@mkdir -p build/
	gcc $(CFLAGS) -I./fake_sdl -Wno-discarded-qualifiers -o $@ -c $<

$(EXE): build-emulator $(OBJECTS)
	gcc $(CFLAGS) -o $@ $(filter %.o,$^)

.PHONY: build
build: $(EXE)

.PHONY: build-emulator
build-emulator:
	$(MAKE) -C ../../.. -j$(shell nprocs)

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
	$(MAKE) -C ../../.. clean
	$(MAKE) -C asm clean
	$(MAKE) clean

.PHONY: debug
debug: $(EXE) build-asm
	gdb $(shell [[ $$TERM = DUMB ]] || echo '-tui') --args $(EXE)

.PHONY: valgrind
valgrind: $(EXE) build-asm
	valgrind --leak-check=full --track-origins=yes $(VGARGS) $<
