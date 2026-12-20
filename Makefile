CXX := x86_64-w64-mingw32-g++
CC := x86_64-w64-mingw32-gcc
HOST_CC ?= gcc
GAME_DIR ?= $(HOME)/.wine/drive_c/Games/GTAVCS20
BUILD_DIR := build

LUAJIT_DIR := third_party/luajit
LUAJIT_LIB := $(LUAJIT_DIR)/src/libluajit.a
LUAJIT_XCFLAGS := -DLUAJIT_ENABLE_FFI=1 -DLUAJIT_ENABLE_LUA52COMPAT

IMGUI_DIR := third_party/imgui
IMGUI_SOURCES := \
	$(IMGUI_DIR)/imgui.cpp \
	$(IMGUI_DIR)/imgui_draw.cpp \
	$(IMGUI_DIR)/imgui_tables.cpp \
	$(IMGUI_DIR)/imgui_widgets.cpp \
	$(IMGUI_DIR)/backends/imgui_impl_dx9.cpp \
	$(IMGUI_DIR)/backends/imgui_impl_win32.cpp
IMGUI_OBJS := $(patsubst $(IMGUI_DIR)/%.cpp,$(BUILD_DIR)/imgui/%.o,$(IMGUI_SOURCES))

MINHOOK_DIR := third_party/minhook
MINHOOK_SOURCES := \
	$(MINHOOK_DIR)/src/buffer.c \
	$(MINHOOK_DIR)/src/hook.c \
	$(MINHOOK_DIR)/src/trampoline.c \
	$(MINHOOK_DIR)/src/hde/hde64.c
MINHOOK_OBJS := $(patsubst $(MINHOOK_DIR)/%.c,$(BUILD_DIR)/minhook/%.o,$(MINHOOK_SOURCES))

LUALIB_CPP_SOURCES := \
	third_party/luafilesystem/lfs.c \
	third_party/lpeg/lpcap.c \
	third_party/lpeg/lpcode.c \
	third_party/lpeg/lpprint.c \
	third_party/lpeg/lptree.c \
	third_party/lpeg/lpvm.c \
	third_party/lua-cjson/lua_cjson.c \
	third_party/lua-cjson/strbuf.c \
	third_party/lua-cjson/fpconv.c \
	third_party/luasocket/src/auxiliar.c \
	third_party/luasocket/src/buffer.c \
	third_party/luasocket/src/compat.c \
	third_party/luasocket/src/except.c \
	third_party/luasocket/src/inet.c \
	third_party/luasocket/src/io.c \
	third_party/luasocket/src/luasocket.c \
	third_party/luasocket/src/mime.c \
	third_party/luasocket/src/options.c \
	third_party/luasocket/src/select.c \
	third_party/luasocket/src/tcp.c \
	third_party/luasocket/src/timeout.c \
	third_party/luasocket/src/udp.c \
	third_party/luasocket/src/wsocket.c
LUALIB_CFLAGS := -DLUASOCKET_NODEBUG -DWINVER=0x600 -D_WIN32_WINNT=0x600

LUASEC_SOURCES := \
	third_party/luasec/src/options.c \
	third_party/luasec/src/x509.c \
	third_party/luasec/src/context.c \
	third_party/luasec/src/ssl.c \
	third_party/luasec/src/config.c \
	third_party/luasec/src/ec.c
LUASEC_CFLAGS := -DWIN32 -DWITH_LUASOCKET -DOPENSSL_API_COMPAT=0x10101000L -Ithird_party/openssl/include -Ithird_party/luasec/src
LUASEC_OBJS := $(patsubst third_party/luasec/src/%.c,$(BUILD_DIR)/lualibs/luasec/%.o,$(LUASEC_SOURCES))
OPENSSL_LIBS := third_party/openssl/lib/libssl.a third_party/openssl/lib/libcrypto.a
LUALIB_OBJS := $(patsubst third_party/%.c,$(BUILD_DIR)/lualibs/%.o,$(LUALIB_CPP_SOURCES))

CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -MMD -MP -Iinclude -Isrc -I$(LUAJIT_DIR)/src \
	-I$(IMGUI_DIR) -I$(IMGUI_DIR)/backends -I$(MINHOOK_DIR)/include -I$(MINHOOK_DIR)/src \
	-DIMGUI_IMPL_WIN32_DISABLE_GAMEPAD
CFLAGS := -O2 -Wall -Wextra -MMD -MP -I$(MINHOOK_DIR)/include -I$(MINHOOK_DIR)/src
LDFLAGS := -shared -Wl,--kill-at -static
LDLIBS := -ld3d9 -lgdi32 -luser32 -limm32 -ldwmapi -lws2_32 -lwinmm -lcrypt32 -ladvapi32 -lshell32 -lbcrypt

CPP_SOURCES := $(wildcard src/*.cpp src/core/*.cpp src/game/*.cpp src/lua/*.cpp src/scm/*.cpp src/ui/*.cpp src/console/*.cpp src/input/*.cpp src/ai/*.cpp)
CPP_OBJS := $(patsubst src/%.cpp,$(BUILD_DIR)/%.o,$(CPP_SOURCES))
DEPS := $(CPP_OBJS:.o=.d) $(IMGUI_OBJS:.o=.d) $(MINHOOK_OBJS:.o=.d) $(LUALIB_OBJS:.o=.d) $(LUASEC_OBJS:.o=.d)

all: moonloader.dll

$(LUAJIT_LIB): FORCE
	$(MAKE) -C $(LUAJIT_DIR) HOST_CC=$(HOST_CC) CROSS=x86_64-w64-mingw32- TARGET_SYS=Windows \
		BUILDMODE=static XCFLAGS="$(LUAJIT_XCFLAGS)"

$(CPP_OBJS): | $(LUAJIT_LIB)

$(BUILD_DIR)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/imgui/%.o: $(IMGUI_DIR)/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/minhook/%.o: $(MINHOOK_DIR)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/lualibs/%.o: third_party/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(LUALIB_CFLAGS) -I$(LUAJIT_DIR)/src -c $< -o $@

$(BUILD_DIR)/lualibs/luasec/%.o: third_party/luasec/src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(LUASEC_CFLAGS) -Ithird_party/luasocket/src -Ithird_party/luasec/src/luasocket -I$(LUAJIT_DIR)/src -c $< -o $@

moonloader.dll: $(LUAJIT_LIB) $(IMGUI_OBJS) $(MINHOOK_OBJS) $(CPP_OBJS) $(LUALIB_OBJS) $(LUASEC_OBJS)
	$(CXX) $(LDFLAGS) -o $@ $(IMGUI_OBJS) $(MINHOOK_OBJS) $(CPP_OBJS) $(LUALIB_OBJS) $(LUASEC_OBJS) $(OPENSSL_LIBS) $(LUAJIT_LIB) $(LDLIBS)

install: all
	@mkdir -p "$(GAME_DIR)/plugins" "$(GAME_DIR)/scripts"
	cp moonloader.dll "$(GAME_DIR)/plugins/.moonloader.dll.tmp"
	mv -f "$(GAME_DIR)/plugins/.moonloader.dll.tmp" "$(GAME_DIR)/plugins/moonloader.dll"

clean:
	rm -rf $(BUILD_DIR) moonloader.dll

-include $(DEPS)

.PHONY: all install clean FORCE
