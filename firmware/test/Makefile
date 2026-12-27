# Host tests for the parts without ESP-IDF dependencies: make -C firmware/test
CFLAGS = -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined -I../main
SRCS = test_keys.c ../main/hid_report.c ../main/key_map.c ../main/key_typing.c

test: run_tests
	./run_tests

run_tests: $(SRCS) $(wildcard ../main/*.h)
	$(CC) $(CFLAGS) $(SRCS) -o $@

.PHONY: test
