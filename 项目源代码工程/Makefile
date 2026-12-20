# 默认交叉编译开发板程序，可在命令行指定 CC 覆盖工具链。
CC = arm-linux-gcc
CFLAGS = -std=gnu11 -O2 -Wall
light_arm: player.c font.h pages.inc motion.inc touch.inc tests.inc
	$(CC) $(CFLAGS) player.c -o light_arm

# 自测使用本机 GCC 和内存模拟屏幕，不依赖开发板。
test: player.c font.h pages.inc motion.inc touch.inc tests.inc
	gcc $(CFLAGS) player.c -o test_album
	./test_album --test
.PHONY: test
