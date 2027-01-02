# Tests without hardware: make -C pi-box/test
CFLAGS = -std=gnu11 -Wall -Wextra -Werror -g -fsanitize=address,undefined -I../src -I../../firmware/main
SRCS = test_box.c ../src/encoders.c ../src/knobs.c ../src/encoder_m5stack.c ../src/evdev_keys.c ../src/config.c ../src/tracker_link.c \
	../src/ble_midi.c ../src/controllers.c \
	../src/bluetooth_pick.c ../../firmware/main/key_map.c ../../firmware/main/key_typing.c

test: run_tests
	./run_tests
	$(MAKE) -C .. build/trackerhead-box
	python3 test_web.py ../build/trackerhead-box
	python3 test_save.py

run_tests: $(SRCS) $(wildcard ../src/*.h)
	$(CC) $(CFLAGS) $(SRCS) -o $@ -lsystemd

.PHONY: test
