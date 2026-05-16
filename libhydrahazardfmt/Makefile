CC      = gcc
CXX     = g++
CFLAGS  = -std=c11 -Wall -Wextra -Iinclude -D_POSIX_C_SOURCE=200809L
CXXFLAGS = -std=c++11 -Wall -Wextra -Iinclude -I../../refs/RE4_DASYZ2_TOOL/YZ2_TOOLS/YZ2 -fpermissive
AR      = ar

LIB_SRC_C = src/archive/pack.c src/compression/lzx.c src/compression/lfs.c src/compression/yz2.c src/compression/yz2_decoder.c
LIB_SRC_CPP = src/compression/yz2.cpp
LIB_OBJ = src/archive/pack.o src/compression/lzx.o src/compression/lfs.o src/compression/yz2.o src/compression/yz2_decoder.o
LIB     = libhydrahazardfmt.a

all: $(LIB)

$(LIB): $(LIB_OBJ)
	$(AR) rcs $@ $^

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -f $(LIB_OBJ) $(LIB)

.PHONY: all clean
