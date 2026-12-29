# step-03-cli —— CLI 操作台
#
# 库源码直接引自 ../step-02-net-details/src（单一演进中的代码库，
# 不复制副本）；本步只新增 cli 层自己的文件。
#
#   make        编译应用 + 测试
#   make test   编译并运行测试（字符串注入，不需要终端）
#   make run    编译并启动交互式 CLI
#   make clean

LIB_DIR := ../step-02-net-details
BUILD   := build

CC      ?= gcc
CFLAGS  := -Wall -Wextra -Werror -std=c11 -O2 \
           -D_CRT_SECURE_NO_WARNINGS \
           -Iinclude -I$(LIB_DIR)/include
# -D_CRT_SECURE_NO_WARNINGS：MSVC 系头文件把 tmpfile/strncpy 标成
# deprecated（-Werror 下编译失败）；这些是标准 C 函数，在
# gcc/Linux 上不需要这个宏，加上也无害。

APP  := $(BUILD)/topo-cli
TEST := $(BUILD)/test_cli

LIB_OBJS := $(BUILD)/graph.o $(BUILD)/net.o $(BUILD)/topo.o
CLI_OBJS := $(BUILD)/cli.o
LIB_HDRS := $(LIB_DIR)/include/graph.h $(LIB_DIR)/include/net.h

all: $(APP) $(TEST)

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/graph.o: $(LIB_DIR)/src/graph.c $(LIB_HDRS) | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/net.o: $(LIB_DIR)/src/net.c $(LIB_HDRS) | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/topo.o: $(LIB_DIR)/src/topo.c $(LIB_HDRS) | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/cli.o: src/cli.c include/cli.h $(LIB_HDRS) | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/main.o: src/main.c include/cli.h $(LIB_HDRS) | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/test_cli.o: tests/test_cli.c include/cli.h $(LIB_HDRS) | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(APP): $(LIB_OBJS) $(CLI_OBJS) $(BUILD)/main.o
	$(CC) $^ -o $@

$(TEST): $(LIB_OBJS) $(CLI_OBJS) $(BUILD)/test_cli.o
	$(CC) $^ -o $@

test: $(TEST)
	./$(TEST)

run: $(APP)
	./$(APP)

clean:
	rm -rf $(BUILD)

.PHONY: all test run clean
