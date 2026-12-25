# Step 1: 网络拓扑图（libtopo.a）—— Linux 版
# 命令行可覆盖（make CC=clang）；不用 ?= —— make 内置默认值会让 ?= 失效
CC      = cc
AR      = ar
CFLAGS  = -Wall -Wextra -Werror -std=c11 -O2 -Iinclude

BUILD   := build
LIB     := $(BUILD)/libtopo.a
OBJ     := $(BUILD)/graph.o
TEST    := $(BUILD)/testapp

all: $(LIB)

$(BUILD):
	mkdir -p $(BUILD)

$(OBJ): src/graph.c include/graph.h | $(BUILD)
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
