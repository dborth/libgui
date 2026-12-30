.PHONY = all wii gc wiiu switch linux wii-clean gc-clean wiiu-clean switch-clean linux-clean

# The console targets need devkitPro. linux needs only a host compiler and SDL3, so it is not part of all
all: wii gc wiiu switch

clean: wii-clean gc-clean wiiu-clean switch-clean linux-clean

wii:
	$(MAKE) -f make/wii.mk

wii-clean:
	$(MAKE) -f make/wii.mk clean

gc:
	$(MAKE) -f make/gc.mk

gc-clean:
	$(MAKE) -f make/gc.mk clean

wiiu:
	$(MAKE) -f make/wiiu.mk

wiiu-clean:
	$(MAKE) -f make/wiiu.mk clean

switch:
	$(MAKE) -f make/switch.mk

switch-clean:
	$(MAKE) -f make/switch.mk clean

linux:
	$(MAKE) -f make/linux.mk

linux-clean:
	$(MAKE) -f make/linux.mk clean
