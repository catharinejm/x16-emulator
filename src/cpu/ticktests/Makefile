SOURCES = ticktests.c
OBJECTS = $(patsubst %.c,build/%.o,$(SOURCES))
INCLUDES = $(wildcard ../*.h) $(wildcard ../*.c)
CFLAGS = -I../ -std=gnu23 -D_GNU_SOURCE -g -Og -Wall -Wextra -Werror -Wno-unused-parameter
EXE = build/ticktests

build/%.o: %.c $(INCLUDES)
	@mkdir -p build/
	gcc $(CFLAGS) -o $@ -c $<

$(EXE): $(OBJECTS)
	gcc $(CFLAGS) -o $@ $^

.PHONY: build
build: $(EXE)

.PHONY: build-emulator
build-emulator:
	$(MAKE) -C ../../.. -j$(shell nprocs)

.PHONY: run
run: $(EXE) build-emulator
	@./$(EXE) $(ARGS)
