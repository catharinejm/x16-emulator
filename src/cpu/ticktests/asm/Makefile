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

RUN_ARGS = -fsroot build/ -c816 -via2 -bas <(echo -en 'BLOAD"TICKTESTS.PRG",8,1,$$810\rSYS$$810\r') $(shell [[ -n $$DEBUG ]] && echo -debug $$(rg "\\b$$DEBUG\\b" $<.sym | head -1 | cut -d' ' -f2)) $(ARGS)

.PHONY: x16emu
x16emu:
	#$(MAKE) -C $(X16_ROOT)/x16-emulator -j$(shell nproc) BUILD_TYPE=Release ARGS=

.PHONY: run
run: $(PRG) x16emu
	@mkdir -p files/
	x16emu $(RUN_ARGS) -run

.PHONY: load
load: $(PRG) x16emu
	@mkdir -p files/
	x16emu $(RUN_ARGS)
