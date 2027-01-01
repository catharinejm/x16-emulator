SOURCES = $(wildcard *.c)
OBJECTS = $(patsubst %.c,build/%.o,$(SOURCES))
INCLUDES = $(wildcard *.h) tables.h $(wildcard ../*.h)

# EXE = build/bus
CFLAGS = -D_GNU_SOURCE -std=gnu23 -I.. -Wall -Wextra -Werror -Wno-unused-parameter -g -Og

.PHONY: all
all: build

tables.h: buildtables.py
	python3 ./buildtables.py

build/%.o: %.c $(INCLUDES)
	@mkdir -p build
	gcc $(CFLAGS) -o $@ -c $<

$(EXE): $(OBJECTS)
	gcc $(CFLAGS) -o $@ $^

# .PHONY: build
# build: $(EXE)
.PHONY: build
build:
	make -C ../../.. -j$(shell nprocs)

.PHONY: clean
clean:
	rm -rfv build/
	make -C ../../.. clean
