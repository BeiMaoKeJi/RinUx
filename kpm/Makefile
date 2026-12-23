# 编译 rinux.kpm：需要 KernelPatch 源码树 + aarch64 交叉 clang
#   make KP_DIR=/path/to/KernelPatch TARGET_COMPILE=aarch64-linux-android-
ifndef KP_DIR
    KP_DIR = ../../KernelPatch
endif

CC = $(TARGET_COMPILE)gcc
CFLAGS += -nostdinc -fno-pic -fno-PIC -fno-pie -fno-stack-protector
CFLAGS += -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-exceptions
CFLAGS += -fvisibility=hidden

INCLUDE_DIRS := include patch/include linux/include linux/arch/arm64/include linux/tools/arch/arm64/include
INCLUDE_FLAGS := -I. $(foreach dir,$(INCLUDE_DIRS),-I$(KP_DIR)/kernel/$(dir))

all:
	@test -n "$(TARGET_COMPILE)" || (echo 'TARGET_COMPILE not set' && exit 1)
	@$(MAKE) rinux.kpm

rinux.kpm: rinux.o
	${CC} -r -o $@ $^

rinux.o: rinux.c
	${CC} $(CFLAGS) $(INCLUDE_FLAGS) -Trinux.lds -c -O2 -o $@ $<

clean:
	rm -f *.kpm *.o

.PHONY: all clean
