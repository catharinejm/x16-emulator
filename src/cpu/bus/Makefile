SOURCES = $(wildcard *.c)
OBJECTS = $(patsubst %.c,build/%.o,$(SOURCES))
INCLUDES = $(wildcard *.h) $(wildcard ../*.h)

EXE = build/bus

CFLAGS = -D_GNU_SOURCE -std=gnu23 -I.. -Wall -Wextra -Werror -Wno-unused-parameter -g -Og

build/%.o: %.c $(INCLUDES)
	@mkdir -p build
	gcc $(CFLAGS) -o $@ -c $<

$(EXE): $(OBJECTS)
	gcc $(CFLAGS) -o $@ $^

.PHONY: build
build: $(EXE)

.PHONY: clean
clean:
	rm -rfv build/
