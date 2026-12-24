include $(DEVKITPRO)/libnx/switch_rules

ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
APP_TITLE := Relay Station

.DELETE_ON_ERROR:
.PHONY: all
all: build/relay-station.nro

build/relay-station.elf: main.c mission.c mission.h checkpoint.c checkpoint.h
	mkdir -p build
	$(CC) $(ARCH) -std=gnu17 -O2 -Wall -Wextra -Werror -D__SWITCH__ -I$(LIBNX)/include \
		-specs=$(LIBNX)/switch.specs main.c mission.c checkpoint.c -L$(LIBNX)/lib -lnx -o $@

build/relay-station.nro: NROFLAGS = --nacp=build/relay-station.nacp
build/relay-station.nro: build/relay-station.elf build/relay-station.nacp
