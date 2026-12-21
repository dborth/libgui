.PHONY = all wii gc wiiu switch linux wii-clean gc-clean wiiu-clean switch-clean linux-clean

# The console targets need devkitPro. linux needs only a host compiler and SDL3, so it is not part of all
all: wii gc wiiu switch

clean: wii-clean gc-clean wiiu-clean switch-clean linux-clean

wii:
	$(MAKE) -f Makefile.wii

wii-clean:
	$(MAKE) -f Makefile.wii clean

gc:
	$(MAKE) -f Makefile.gc

gc-clean:
	$(MAKE) -f Makefile.gc clean

wiiu:
	$(MAKE) -f Makefile.wiiu

wiiu-clean:
	$(MAKE) -f Makefile.wiiu clean

switch:
	$(MAKE) -f Makefile.switch

switch-clean:
	$(MAKE) -f Makefile.switch clean

linux:
	$(MAKE) -f Makefile.linux

linux-clean:
	$(MAKE) -f Makefile.linux clean
