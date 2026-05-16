CC = gcc
CFLAGS = -std=c99 -Wall -Wextra -O2 \
         -I libhydrahazardfmt/include \
         -D_POSIX_C_SOURCE=200809L
AR = ar
ARFLAGS = rcs
OUT = out

LIB_SRCS = \
    libhydrahazardfmt/src/compression/lzx.c \
    libhydrahazardfmt/src/compression/lfs.c \
    libhydrahazardfmt/src/compression/yz2.c \
    libhydrahazardfmt/src/compression/yz2_decoder.c \
    libhydrahazardfmt/src/archive/pack.c \
    libhydrahazardfmt/src/archive/udas.c

LIB_OBJS = \
    $(OUT)/compression/lzx.o \
    $(OUT)/compression/lfs.o \
    $(OUT)/compression/yz2.o \
    $(OUT)/compression/yz2_decoder.o \
    $(OUT)/archive/pack.o \
    $(OUT)/archive/udas.o

LIB = $(OUT)/libhydrahazardfmt.a

TOOLS = \
    $(OUT)/lfsx \
    $(OUT)/yz2cli \
    $(OUT)/packcli \
    $(OUT)/udascli

all: $(LIB) $(TOOLS)

include tools/tools.mk

$(OUT)/compression/%.o: libhydrahazardfmt/src/compression/%.c
	@mkdir -p $(OUT)/compression
	$(CC) $(CFLAGS) -c -o $@ $<

$(OUT)/archive/%.o: libhydrahazardfmt/src/archive/%.c
	@mkdir -p $(OUT)/archive
	$(CC) $(CFLAGS) -c -o $@ $<

$(LIB): $(LIB_OBJS)
	$(AR) $(ARFLAGS) $@ $^

clean:
	rm -rf $(OUT)

.PHONY: all clean
