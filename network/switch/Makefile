include $(DEVKITPRO)/libnx/switch_rules

ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
APP_TITLE := LAN Probe

.PHONY: all
all: build/lan-probe.nro

build/lan-probe.elf: main.c
	mkdir -p build
	$(CC) $(ARCH) -std=gnu17 -O2 -Wall -Wextra -Werror -D__SWITCH__ -I$(LIBNX)/include \
		-specs=$(LIBNX)/switch.specs $< -L$(LIBNX)/lib -lnx -o $@

build/lan-probe.nro: NROFLAGS = --nacp=build/lan-probe.nacp
build/lan-probe.nro: build/lan-probe.elf build/lan-probe.nacp
