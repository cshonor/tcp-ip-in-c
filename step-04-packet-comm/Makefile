# step-04-packet-comm —— 数据包收发框架（comm 层）
#
# 本目录是完整独立的项目：拓扑库（graph/net/topo）、CLI 层、
# comm 层的源码全部在 src/、include/ 里，构建规则从 0 到 1 写全，
# 不跨目录引用。
#
#   make        编译应用 + 测试
#   make test   编译并运行测试（字符串注入，不需要终端）
#   make run    编译并启动交互式 CLI（ping/flood 可手工触发发包）
#   make clean

BUILD   := build

CC      ?= gcc
CFLAGS  := -Wall -Wextra -Werror -std=c11 -O2 \
           -D_CRT_SECURE_NO_WARNINGS \
           -Iinclude
# -D_CRT_SECURE_NO_WARNINGS：MSVC 系头文件把 tmpfile/strncpy 标成
# deprecated（-Werror 下编译失败）；这些是标准 C 函数，在
# gcc/Linux 上不需要这个宏，加上也无害。

APP  := $(BUILD)/topo-cli
TEST := $(BUILD)/test_cli

HDRS := include/graph.h include/net.h include/cli.h include/comm.h

all: $(APP) $(TEST)

$(BUILD):
	mkdir -p $(BUILD)

# ---- 拓扑库（自 step-03 继承，本目录自有一份） ------------------------
$(BUILD)/graph.o: src/graph.c $(HDRS) | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/net.o: src/net.c $(HDRS) | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/topo.o: src/topo.c $(HDRS) | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

# ---- comm 层（本步新增） ---------------------------------------------
$(BUILD)/comm.o: src/comm.c $(HDRS) | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

# ---- CLI 层 ------------------------------------------------------------
$(BUILD)/cli.o: src/cli.c $(HDRS) | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/main.o: src/main.c $(HDRS) | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/test_cli.o: tests/test_cli.c $(HDRS) | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

# ---- 链接 --------------------------------------------------------------
$(APP): $(BUILD)/main.o $(BUILD)/cli.o $(BUILD)/comm.o \
        $(BUILD)/graph.o $(BUILD)/net.o $(BUILD)/topo.o
	$(CC) $^ -o $@

$(TEST): $(BUILD)/test_cli.o $(BUILD)/cli.o $(BUILD)/comm.o \
         $(BUILD)/graph.o $(BUILD)/net.o $(BUILD)/topo.o
	$(CC) $^ -o $@

test: $(TEST)
	./$(TEST)

run: $(APP)
	./$(APP)

clean:
	rm -rf $(BUILD)

.PHONY: all test run clean
