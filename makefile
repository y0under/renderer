BUILD_DIR ?= build

.PHONY: build run test

build:
	cmake -S . -B "$(BUILD_DIR)"
	cmake --build "$(BUILD_DIR)"

run: build
	"$(BUILD_DIR)/app" $(if $(MODE),--mode "$(MODE)") $(if $(MODEL),-- "$(MODEL)")

test: build
	ctest --test-dir "$(BUILD_DIR)" --output-on-failure
