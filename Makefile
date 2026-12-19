CXX := x86_64-w64-mingw32-g++
CC := x86_64-w64-mingw32-gcc
GAME_DIR ?= $(HOME)/.wine/drive_c/Games/GTAVCS20
BUILD_DIR := build

CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -Iinclude -Isrc -Ithird_party/lua
CFLAGS := -O2 -Wall -Wextra -Ithird_party/lua
LDFLAGS := -shared -Wl,--kill-at -static -luser32

LUA_C := $(filter-out lua.c luac.c print.c,$(notdir $(wildcard third_party/lua/*.c)))
LUA_OBJS := $(patsubst %.c,$(BUILD_DIR)/lua/%.o,$(LUA_C))

CPP_SOURCES := $(wildcard src/*.cpp src/core/*.cpp src/game/*.cpp src/lua/*.cpp src/scm/*.cpp)
CPP_OBJS := $(patsubst src/%.cpp,$(BUILD_DIR)/%.o,$(CPP_SOURCES))

all: moonloader.dll

$(BUILD_DIR)/lua/%.o: third_party/lua/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

moonloader.dll: $(LUA_OBJS) $(CPP_OBJS)
	$(CXX) $(LDFLAGS) -o $@ $^

install: all
	@mkdir -p "$(GAME_DIR)/plugins" "$(GAME_DIR)/scripts"
	cp moonloader.dll "$(GAME_DIR)/plugins/moonloader.dll"

clean:
	rm -rf $(BUILD_DIR) moonloader.dll

.PHONY: all install clean
