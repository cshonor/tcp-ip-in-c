# Step 1: 静态图库（libgraph.a）
# 命令行可覆盖（make CC=gcc AR=ar）；不用 ?= —— make 内置默认值会让 ?= 失效
CC      = clang
AR      = llvm-ar
CFLAGS  = -Wall -Wextra -Werror -std=c11 -O2 -Iinclude

BUILD   := build
LIB     := $(BUILD)/libgraph.a
OBJ     := $(BUILD)/graph.o
TEST    := $(BUILD)/test_graph.exe

all: $(LIB)

$(BUILD):
	mkdir -p $(BUILD)

$(OBJ): src/graph.c include/graph.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(LIB): $(OBJ)
	$(AR) rcs $@ $^

# 测试：链接一个可执行文件跑 BFS/DFS（Windows 主机若无 CRT 就在 Mac/Pi 上跑）
test: $(TEST)
	$(TEST)

$(TEST): tests/test_graph.c $(LIB)
	$(CC) $(CFLAGS) $< $(LIB) -o $@

clean:
	rm -rf $(BUILD)

.PHONY: all test clean
