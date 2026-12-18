CC      ?= cc
CFLAGS  := -std=c99 -Wall -Wextra -Werror -O2 -Isrc
LDFLAGS := -lm

BUILD_DIR := build_tests
TARGET    := $(BUILD_DIR)/test_skeleton

SRCS := \
	src/cdc_proto.c \
	src/ec11.c \
	src/input_bus.c \
	src/keymap_hid.c \
	tests/test_skeleton.c

.PHONY: test clean

test: $(TARGET)
	./$(TARGET)

$(TARGET): $(SRCS)
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SRCS) -o $(TARGET) $(LDFLAGS)

clean:
	rm -rf $(BUILD_DIR)
