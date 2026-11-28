BUILD_DIR := build
BIN       := $(BUILD_DIR)/server

.PHONY: all config build run clean

all: build

$(BUILD_DIR)/CMakeCache.txt: CMakeLists.txt
	cmake -B $(BUILD_DIR)
	ln -sf $(BUILD_DIR)/compile_commands.json .

config: $(BUILD_DIR)/CMakeCache.txt

build: $(BUILD_DIR)/CMakeCache.txt
	cmake --build $(BUILD_DIR) -j$$(nproc)


run: build
	set -a && [ -f .env ] && . ./.env && set +a && ./$(BIN)


clean:
	rm -rf $(BUILD_DIR) compile_commands.json
