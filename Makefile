CC ?= cc
PKG_CONFIG ?= pkg-config
LUA_PKG ?= lua5.5
BIN_NAME ?= moonlet

BUILD_FOLDER := build
CFLAGS ?= -O2 -g -std=c11 -Wall -Wextra -Wpedantic
LUA_CFLAGS := $(shell $(PKG_CONFIG) --cflags $(LUA_PKG) 2>/dev/null)
LUA_LIBS := $(shell $(PKG_CONFIG) --libs $(LUA_PKG) 2>/dev/null)
LUA_SDK_STAMP := $(BUILD_FOLDER)/.lua-sdk-5.5.1

MODULES := greeter mathx find
MODULE_OUTPUTS := $(addprefix $(BUILD_FOLDER)/modules/,$(addsuffix .so,$(MODULES)))

ifeq ($(shell uname -s),Darwin)
  SHARED_FLAGS := -bundle -undefined dynamic_lookup
else
  SHARED_FLAGS := -shared
endif

.PHONY: all test clean check-deps

.SECONDEXPANSION:
$(BUILD_FOLDER)/modules/%.so: modules/$$*/$$*.c $(LUA_SDK_STAMP) | check-deps
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(LUA_CFLAGS) -fPIC $(SHARED_FLAGS) -o $@ $<

all: $(BUILD_FOLDER)/$(BIN_NAME) $(MODULE_OUTPUTS)

check-deps:
	@version=$$($(PKG_CONFIG) --modversion $(LUA_PKG) 2>/dev/null); \
	 if [ "$$version" != '5.5.1' ]; then \
	  printf 'Lua 5.5.1 development files required (pkg-config %s reports %s).\n' '$(LUA_PKG)' "$${version:-not found}" >&2; \
	  printf 'Install Lua 5.5.1 or choose its pkg-config entry with LUA_PKG.\n' >&2; \
	  exit 1; \
	 fi

$(LUA_SDK_STAMP): | check-deps
	@mkdir -p build
	@touch $@

$(BUILD_FOLDER)/$(BIN_NAME): src/main.c $(LUA_SDK_STAMP) | check-deps
	@mkdir -p build
	$(CC) $(CFLAGS) $(LUA_CFLAGS) -o $@ $< $(LUA_LIBS)

repl: all
	./$(BUILD_FOLDER)/$(BIN_NAME)


# Need to do this better
test: all
	@printf "\nTesting Moonlet...\n\n"

	@if ./$(BUILD_FOLDER)/$(BIN_NAME) -e 'assert(host.lua_release == "Lua 5.5.1")' >/dev/null 2>&1; then \
		echo "  [PASS] Runtime running on 5.5.1"; \
	else \
		echo "  [FAIL] Runtime version mismatch: expected 5.5.1, got $$(./$(BUILD_FOLDER)/$(BIN_NAME) -e 'print(host.lua_release:match("[0-9.]+"))')"; exit 1; \
	fi

	@if output=$$(./$(BUILD_FOLDER)/$(BIN_NAME) --module-dir ./$(BUILD_FOLDER)/modules tests/integration.lua 2>&1); then \
		echo "  [PASS] Native module loading"; \
	else \
		printf '%s\n' "$$output"; \
		echo "  [FAIL] Native module loading"; exit 1; \
	fi

	@if output=$$(./$(BUILD_FOLDER)/$(BIN_NAME) --module-dir ./$(BUILD_FOLDER)/modules tests/find_test.lua . 2>&1); then \
		echo "  [PASS] Find module"; \
	else \
		printf '%s\n' "$$output"; \
		echo "  [FAIL] Find module"; exit 1; \
	fi

	@if ./$(BUILD_FOLDER)/$(BIN_NAME) examples/sample_app >/dev/null 2>&1; then \
		echo "  [PASS] Folder execution"; \
	else \
		echo "  [FAIL] Folder execution"; exit 1; \
	fi

	@if printf '= 2 + 3\n.quit\n' | ./$(BUILD_FOLDER)/$(BIN_NAME) | grep -q '5'; then \
		echo "  [PASS] REPL"; \
	else \
		echo "  [FAIL] REPL"; exit 1; \
	fi

	@printf "\nAll tests passed!\n"

clean:
	$(RM) -rf ./$(BUILD_FOLDER)/
