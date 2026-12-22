# GBANOID - builds build/gbanoid.gba with arm-none-eabi-gcc and python3.
#
#   make          build the ROM
#   make run      build and open it in mGBA
#   make deploy   build and copy it to the Analogue Pocket SD card

NAME    := gbanoid
BUILD   := build
CC      := arm-none-eabi-gcc
OBJCOPY := arm-none-eabi-objcopy
PY      := python3

POCKET  ?= /Volumes/ANALOGUE
CORE    ?= tools/core/mgba_libretro.dylib

CFLAGS  := -mcpu=arm7tdmi -mthumb -mthumb-interwork -O2 -std=gnu11 -ffreestanding \
           -fno-strict-aliasing -ffunction-sections -fdata-sections \
           -Wall -Wextra -Isrc -I$(BUILD)
LDFLAGS := -nostdlib -nostartfiles -T gba.ld -Wl,--gc-sections -Wl,-Map,$(BUILD)/$(NAME).map -Wl,--no-warn-rwx-segments

OBJS := $(BUILD)/crt0.o $(BUILD)/main.o $(BUILD)/sfx.o $(BUILD)/gen.o $(BUILD)/snd.o \
        $(BUILD)/music.o $(BUILD)/music_data.o

all: $(BUILD)/$(NAME).gba

$(BUILD)/gen.c: tools/gen.py tools/icons.py levels.txt
	@mkdir -p $(BUILD)
	$(PY) tools/gen.py levels.txt $(BUILD)

$(BUILD)/gen.h: $(BUILD)/gen.c

$(BUILD)/snd.c: tools/synth.py
	@mkdir -p $(BUILD)
	$(PY) tools/synth.py $(BUILD)

$(BUILD)/snd.h: $(BUILD)/snd.c

$(BUILD)/music.c: tools/music.py tools/synth.py
	@mkdir -p $(BUILD)
	$(PY) tools/music.py $(BUILD)

$(BUILD)/music.h $(BUILD)/music.s: $(BUILD)/music.c

$(BUILD)/music.o: $(BUILD)/music.c src/gba.h
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/music_data.o: $(BUILD)/music.s
	$(CC) -mcpu=arm7tdmi -c $< -o $@

$(BUILD)/snd.o: $(BUILD)/snd.c src/gba.h
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/crt0.o: src/crt0.s
	@mkdir -p $(BUILD)
	$(CC) -mcpu=arm7tdmi -mthumb-interwork -c $< -o $@

$(BUILD)/gen.o: $(BUILD)/gen.c src/gba.h
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: src/%.c src/gba.h src/sfx.h $(BUILD)/gen.h $(BUILD)/snd.h $(BUILD)/music.h
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/$(NAME).elf: $(OBJS) gba.ld
	$(CC) $(CFLAGS) $(LDFLAGS) $(OBJS) -lgcc -o $@

$(BUILD)/$(NAME).gba: $(BUILD)/$(NAME).elf tools/gbafix.py
	$(OBJCOPY) -O binary $< $@
	$(PY) tools/gbafix.py $@

run: all
	open -a mGBA $(BUILD)/$(NAME).gba

deploy: all
	@test -d "$(POCKET)/Assets/gba/common" || { echo "Pocket SD card not found at $(POCKET)"; exit 1; }
	cp $(BUILD)/$(NAME).gba "$(POCKET)/Assets/gba/common/$(NAME).gba"
	@echo "copied to $(POCKET)/Assets/gba/common/$(NAME).gba"

$(BUILD)/harness: tools/harness.c
	@mkdir -p $(BUILD)
	/usr/bin/clang -O1 -o $@ $<

clean:
	rm -rf $(BUILD)

.PHONY: all run deploy clean
