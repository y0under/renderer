BUILD_DIR ?= build

.PHONY: build run test

build:
	cmake -S . -B "$(BUILD_DIR)"
	cmake --build "$(BUILD_DIR)"

run: build
	"$(BUILD_DIR)/app" $(if $(MODE),--mode "$(MODE)") $(if $(SCENE),--scene "$(SCENE)") \
	  $(if $(METHOD),--method "$(METHOD)") $(if $(VIEW),--view "$(VIEW)") \
	  $(if $(RESOLUTION),--resolution "$(RESOLUTION)") $(if $(OUTPUT),--output "$(OUTPUT)") \
	  $(if $(CAPTURE),--capture "$(CAPTURE)") \
	  $(if $(FRAMES),--frames "$(FRAMES)") $(if $(MODEL),-- "$(MODEL)")

test: build
	ctest --test-dir "$(BUILD_DIR)" --output-on-failure
