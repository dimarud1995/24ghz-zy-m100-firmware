# Host unit tests for the portable firmware core (no hardware needed).
CC      ?= cc
SRC_DIR := ../firmware/src
CFLAGS  := -std=c11 -Wall -Wextra -Werror -Wshadow -g -O1 -I$(SRC_DIR) -I. \
           -fsanitize=address,undefined -fno-omit-frame-pointer
CORE    := $(SRC_DIR)/radar.c $(SRC_DIR)/tuya.c $(SRC_DIR)/filter.c $(SRC_DIR)/settings.c $(SRC_DIR)/track.c $(SRC_DIR)/ui.c $(SRC_DIR)/app.c
TESTS   := test_main.c test_radar.c test_tuya.c test_filter.c test_settings.c test_track.c test_ui.c test_app.c fake_hal.c
BIN     := build/run_tests

.PHONY: test clean
test: $(BIN)
	./$(BIN)

$(BIN): $(CORE) $(TESTS) $(wildcard $(SRC_DIR)/*.h) $(wildcard *.h)
	@mkdir -p build
	$(CC) $(CFLAGS) $(CORE) $(TESTS) -o $@

clean:
	rm -rf build
