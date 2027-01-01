# 3dscontext boot launcher (see source/boot/main.c): make -f Makefile.boot -> 3dscontext-boot.3dsx
.SUFFIXES:

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

include $(DEVKITARM)/3ds_rules

SRC := source/boot/main.c source/sysmod.c source/core/trigger.c
ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS := -g -Wall -Wextra -Wstack-usage=8192 -Werror=stack-usage=8192 -O2 -mword-relocations -ffunction-sections \
	$(ARCH) -std=gnu11 -D__3DS__ -Isource -Isource/core -I$(CTRULIB)/include

3dscontext-boot.3dsx: 3dscontext-boot.elf
	3dsxtool $< $@

3dscontext-boot.elf: $(SRC) $(wildcard source/*.h source/core/*.h)
	$(CC) $(CFLAGS) $(SRC) -specs=3dsx.specs -g $(ARCH) -L$(CTRULIB)/lib -lctru -lm -o $@

clean:
	rm -f 3dscontext-boot.elf 3dscontext-boot.3dsx

.PHONY: clean
