CC ?= clang
CFLAGS ?= -std=gnu11 -g -O0 -Wall -Wextra
CPPFLAGS ?= -Iinclude -I.
OUT := build-ai

SRC := $(filter-out src/main.c,$(wildcard src/*.c))

GROUP ?= product_cart
TEST_SRC ?= test_$(GROUP).c
RUN_FN ?= run_$(GROUP)_tests

TEST_FILES := $(filter-out test_main.c test_runner.c test_util.c,$(wildcard test_*.c))

.PHONY: run all clean

$(OUT)/$(GROUP): $(TEST_SRC) test_util.c test_runner.c $(SRC)
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(CPPFLAGS) -DRUN_FN=$(RUN_FN) $^ -o $@

run: $(OUT)/$(GROUP)
	./$(OUT)/$(GROUP)

all: test_main.c test_util.c $(TEST_FILES) $(SRC)
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(CPPFLAGS) $^ -o $(OUT)/all
	./$(OUT)/all

clean:
	rm -rf $(OUT)