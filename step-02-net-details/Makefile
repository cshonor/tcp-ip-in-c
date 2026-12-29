# Step 2: 网络细节（libtopo.a：拓扑 + 地址属性）—— Linux 版
# 命令行可覆盖（make CC=clang）；不用 ?= —— make 内置默认值会让 ?= 失效
CC      = cc
AR      = ar
CFLAGS  = -Wall -Wextra -Werror -std=c11 -O2 -Iinclude

BUILD   := build
LIB     := $(BUILD)/libtopo.a
OBJ     := $(BUILD)/graph.o $(BUILD)/net.o $(BUILD)/topo.o
TEST    := $(BUILD)/testapp

all: $(LIB)

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/graph.o: src/graph.c include/graph.h include/net.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/net.o: src/net.c include/graph.h include/net.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/topo.o: src/topo.c include/graph.h include/net.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(LIB): $(OBJ)
	$(AR) rcs $@ $^

test: $(TEST)
	./$(TEST)

$(TEST): tests/testapp.c $(LIB)
	$(CC) $(CFLAGS) $< $(LIB) -o $@

clean:
	rm -rf $(BUILD)

.PHONY: all test clean
