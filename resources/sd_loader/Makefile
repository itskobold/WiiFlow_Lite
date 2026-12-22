#---------------------------------------------------------------------------------
# WiiFlow Loader: the small dol to install in Priiloader (see source/main.c)
# Needs out/bins/app_booter.bin, which the top Makefile builds first.
#---------------------------------------------------------------------------------
.SUFFIXES:

ifeq ($(strip $(DEVKITPPC)),)
$(error "Please set DEVKITPPC in your environment. export DEVKITPPC=<path to>devkitPPC")
endif

include $(DEVKITPPC)/wii_rules

TARGET	:=	boot
ROOT	:=	../..
BUILD	:=	build
BOOTER	:=	$(ROOT)/out/bins/app_booter.bin

CFLAGS	:=	-Os -std=gnu11 -Wall -Wextra $(MACHDEP) -ffunction-sections -fdata-sections \
			-I$(ROOT)/portlibs/include -I$(LIBOGC_INC)
LDFLAGS	:=	$(MACHDEP) -Wl,--gc-sections -Wl,-Map,$(BUILD)/$(TARGET).map
LIBS	:=	-L$(ROOT)/portlibs/lib -L$(LIBOGC_LIB) -lcustomfat -logc -lm

.PHONY: all clean

all: $(TARGET).dol

$(TARGET).dol: $(BUILD)/$(TARGET).elf
	@elf2dol $< $@
	@echo output ... $(TARGET).dol

$(BUILD)/$(TARGET).elf: $(BUILD)/main.o $(BUILD)/app_booter.o
	@echo linking ... $(TARGET).elf
	@$(CC) $^ $(LDFLAGS) $(LIBS) -o $@

$(BUILD)/main.o: source/main.c Makefile
	@mkdir -p $(BUILD)
	@echo main.c
	@$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/app_booter.o: $(BOOTER)
	@mkdir -p $(BUILD)
	@echo app_booter.bin
	@bin2s -a 32 $< | $(AS) -o $@

clean:
	@rm -fr $(BUILD) $(TARGET).dol
