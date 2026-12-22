.PHONY = all clean run dvd_player
CURDIR_TMP := $(CURDIR)

all:
	@echo Make App Booter
	@$(MAKE) --no-print-directory -C $(CURDIR_TMP)/resources/app_booter \
			-f $(CURDIR_TMP)/resources/app_booter/Makefile
	@mv -u $(CURDIR_TMP)/resources/app_booter/app_booter.bin \
		$(CURDIR_TMP)/out/bins/app_booter.bin

	@echo Make WiiFlow Booter
	@$(MAKE) --no-print-directory -C $(CURDIR_TMP)/resources/wiiflow_game_booter \
		-f $(CURDIR_TMP)/resources/wiiflow_game_booter/Makefile
	@mv -u $(CURDIR_TMP)/resources/wiiflow_game_booter/booter.bin \
		$(CURDIR_TMP)/out/bins/ext_booter.bin

	@echo Make WiiFlow Loader
	@mkdir -p $(CURDIR_TMP)/out/loader
	@$(MAKE) --no-print-directory -C $(CURDIR_TMP)/resources/sd_loader \
		-f $(CURDIR_TMP)/resources/sd_loader/Makefile
	@mv $(CURDIR_TMP)/resources/sd_loader/boot.dol $(CURDIR_TMP)/out/loader/boot.dol

	@echo Make WiiFlow Main
	@$(MAKE) --no-print-directory -C $(CURDIR_TMP) -f $(CURDIR_TMP)/Makefile.main

# WiiFlow's DVD player: its own toolchain (see resources/dvd_player/README.txt), so it isn't
# part of "all", which uses the built one in out/bins.
DVD_DEVKITPRO ?= /opt/devkitpro
dvd_player:
	@echo Make DVD Player
	@DEVKITPRO=$(DVD_DEVKITPRO) DEVKITPPC=$(DVD_DEVKITPRO)/devkitPPC \
		$(MAKE) --no-print-directory -C resources/dvd_player
	@cp resources/dvd_player/dvd_player.dol out/bins/dvd_player.dol

clean:
	@echo Cleanup App Booter
	@$(MAKE) --no-print-directory -C $(CURDIR_TMP)/resources/app_booter \
			-f $(CURDIR_TMP)/resources/app_booter/Makefile clean

	@echo Cleanup WiiFlow Booter
	@$(MAKE) --no-print-directory -C $(CURDIR_TMP)/resources/wiiflow_game_booter \
			-f $(CURDIR_TMP)/resources/wiiflow_game_booter/Makefile clean

	@echo Cleanup WiiFlow Loader
	@$(MAKE) --no-print-directory -C $(CURDIR_TMP)/resources/sd_loader \
		-f $(CURDIR_TMP)/resources/sd_loader/Makefile clean

	@echo Cleanup WiiFlow Main
	@$(MAKE) --no-print-directory -C $(CURDIR_TMP) -f $(CURDIR_TMP)/Makefile.main clean
run:
	@$(MAKE) --no-print-directory -C $(CURDIR_TMP) -f $(CURDIR_TMP)/Makefile.main run
