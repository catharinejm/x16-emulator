X16_ROOT ?= $(HOME)/code/cx16
SOURCES = $(wildcard *.s)
INCLUDES = $(wildcard *.inc) $(wildcard inc/*.inc)
C816_OBJECTS = $(patsubst %.s,build/%.c816.o,$(SOURCES))
C02_OBJECTS = $(patsubst %.s,build/%.c02.o,$(SOURCES))

PRG = build/ticktests.prg
PRG_C02 = build/ticktests_c02.prg

CA65_ARGS = -I$(X16_ROOT) -I./inc -tnone -g --warnings-as-errors --merge-scopes --feature underline_in_numbers --feature string_escapes --feature org_per_seg --verbose

LD65_ARGS = -Ln $@.sym -m $@.map -C mem.cfg

.DEFAULT: all
.PHONY: all
all: build build-c02

build/%.c816.o: %.s $(INCLUDES)
	@mkdir -p build
	ca65 $(CA65_ARGS) --cpu 65816 -o $@ $<

build/%.c02.o: %.s $(INCLUDES)
	@mkdir -p build
	ca65 $(CA65_ARGS) -DBUILD_65C02=1 --cpu W65C02 -o $@ $<

$(PRG): $(C816_OBJECTS) mem.cfg
	ld65 $(LD65_ARGS) -o $@ $(filter %.o,$^)

$(PRG_C02): $(C02_OBJECTS) mem.cfg
	ld65 $(LD65_ARGS) -o $@ $(filter %.o,$^)

.PHONY: build
build: $(PRG)

.PHONY: build-c02
build-c02: $(PRG_C02)

.PHONY: clean
clean:
	rm -rfv build

RUN_ARGS = -fsroot build/ -c816 -via2 -bas <(echo -en 'LOAD"$(PRGLOAD)",8,1\rSYS$$810\r') $(shell [[ -n $$DEBUG ]] && echo -debug $$(rg "\\b$$DEBUG\\b" $<.sym | head -1 | cut -d' ' -f2)) $(ARGS)

.PHONY: x16emu
x16emu:
	#$(MAKE) -C $(X16_ROOT)/x16-emulator -j$(shell nproc) BUILD_TYPE=Release ARGS=

.PHONY: run
run: PRGLOAD=TICKTESTS.PRG
run: $(PRG) x16emu
	@mkdir -p files/
	x16emu $(RUN_ARGS) -run

.PHONY: run-c02
run-c02: PRGLOAD=TICKTESTS_C02.PRG
run-c02: $(PRG_C02) x16emu
	@mkdir -p files/
	x16emu $(RUN_ARGS) -c02 -run

.PHONY: load
load: PRGLOAD=TICKTESTS.PRG
load: $(PRG) x16emu
	@mkdir -p files/
	x16emu $(RUN_ARGS)

.PHONY: load-c02
load-c02: PRGLOAD=TICKTESTS_C02.PRG
load-c02: $(PRG_C02) x16emu
	@mkdir -p files/
	x16emu $(RUN_ARGS) -c02
