# Step 1: 静态图库（libgraph.a）—— Linux 版
# 命令行可覆盖（make CC=clang）；不用 ?= —— make 内置默认值会让 ?= 失效
CC      = cc
AR      = ar
CFLAGS  = -Wall -Wextra -Werror -std=c11 -O2 -Iinclude

BUILD   := build
LIB     := $(BUILD)/libgraph.a
OBJ     := $(BUILD)/graph.o
TEST    := $(BUILD)/test_graph

all: $(LIB)

$(BUILD):
	mkdir -p $(BUILD)

$(OBJ): src/graph.c include/graph.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(LIB): $(OBJ)
	$(AR) rcs $@ $^

# 测试：链接一个可执行文件跑 BFS/DFS
test: $(TEST)
	./$(TEST)

$(TEST): tests/test_graph.c $(LIB)
	$(CC) $(CFLAGS) $< $(LIB) -o $@

clean:
	rm -rf $(BUILD)

.PHONY: all test clean
