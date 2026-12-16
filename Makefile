# minishell Makefile
# 用法：
#   make        编译生成 ./minishell
#   make run    编译并运行
#   make test   编译并运行自动化测试
#   make clean  清理编译产物

CC      = gcc
CFLAGS  = -Wall -Wextra -g -O2 -std=gnu11 -Iinclude
LDFLAGS =
TARGET  = minishell

SRCS    = $(wildcard src/*.c)
OBJS    = $(SRCS:.c=.o)
HEADERS = $(wildcard include/*.h)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDFLAGS)

src/%.o: src/%.c $(HEADERS)
	$(CC) $(CFLAGS) -c -o $@ $<

run: $(TARGET)
	./$(TARGET)

test: $(TARGET)
	bash tests/run_tests.sh

clean:
	rm -f $(OBJS) $(TARGET)

.PHONY: all run test clean
