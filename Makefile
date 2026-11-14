CC         ?= gcc
CFLAGS     ?= -O2 -g -Wall -Wextra -Wno-unused-parameter
PKG_CONFIG ?= pkg-config

GTK_CFLAGS    := $(shell $(PKG_CONFIG) --cflags gtk4)
GTK_LIBS      := $(shell $(PKG_CONFIG) --libs gtk4)
NAUTILUS_LIBS := -l:libnautilus-extension.so.4

BUILD  := build
TARGET := $(BUILD)/libnautilus-sidebar-icons.so
SRC    := src/sidebar-icons.c
HDR    := src/nautilus-extension-compat.h

all: $(TARGET)

$(TARGET): $(SRC) $(HDR)
	@mkdir -p $(BUILD)
	$(CC) -shared -fPIC $(CFLAGS) $(GTK_CFLAGS) -Isrc -o $@ $(SRC) $(GTK_LIBS) $(NAUTILUS_LIBS)

clean:
	rm -rf $(BUILD)

test: $(TARGET)
	$(CC) $(CFLAGS) $(GTK_CFLAGS) -Isrc -o $(BUILD)/test tests/test.c $(GTK_LIBS) $(NAUTILUS_LIBS)
	$(BUILD)/test

.PHONY: all clean test
