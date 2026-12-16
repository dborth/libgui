.PHONY = all wii gc wiiu switch wii-clean gc-clean wiiu-clean switch-clean

all: wii gc wiiu switch

clean: wii-clean gc-clean wiiu-clean switch-clean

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
