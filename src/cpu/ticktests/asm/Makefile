X16_ROOT ?= $(HOME)/code/cx16
SOURCES = $(wildcard *.s)
INCLUDES = $(wildcard *.inc) $(wildcard inc/*.inc)
OBJECTS = $(patsubst %.s,build/%.o,$(SOURCES))

PRG = build/ticktests.prg

.DEFAULT: all
.PHONY: all
all: build

build/%.o: %.s $(INCLUDES)
	@mkdir -p build
	ca65 -I$(X16_ROOT) -I./inc -tnone -g --cpu 65816 --warnings-as-errors --merge-scopes --feature underline_in_numbers --feature string_escapes --feature org_per_seg --verbose -o $@ $<

$(PRG): $(OBJECTS) mem.cfg
	ld65 -Ln $@.sym -m $@.map -C mem.cfg -o $@ $(filter %.o,$^)

.PHONY: build
build: $(PRG)

.PHONY: clean
clean:
	rm -rfv build $(PRG)
