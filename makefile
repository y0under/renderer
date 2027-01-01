BUILD_DIR ?= build
JOBS ?= 8
build_dir = $(BUILD_DIR)$(if $(CONFIG),/$(CONFIG))

# CMake uses CXX only when creating a new build tree. Keep explicit choices.
ifeq ($(shell uname -s)-$(origin CXX),Darwin-default)
llvm_cxx := $(wildcard $(addsuffix /bin/clang++,$(shell brew --prefix llvm 2>/dev/null)))
ifneq ($(llvm_cxx),)
export CXX := $(llvm_cxx)
endif
endif

.DEFAULT_GOAL := build
.PHONY: help build build-debug build-release run run-gbuffer run-oil record-quality benchmark
.PHONY: test test-gpu validate-shaders verify

help:
	@printf '%s\n' \
	  'make build             通常ビルド（make の既定）' \
	  'make build-debug       Debug ビルド' \
	  'make build-release     Release ビルド' \
	  'make run               OBJ のプレビュー' \
	  'make run-gbuffer       G-buffer の表示（S1、入力色）' \
	  'make run-oil           油彩 B0 の表示（S1）' \
	  'make record-quality    Release で B0 の品質を記録（CAPTURE=0,60,75 で画像も保存）' \
	  'make benchmark         Release で B0 の性能を計測' \
	  'make test              CTest の実行（既定は CPU のみ）' \
	  'make test-gpu          GPU テストのみ実行（既定は Debug）' \
	  'make validate-shaders  SPIR-V の検証' \
	  'make verify            Debug と Release で全テストと SPIR-V の検証' \
	  '' \
	  'make run-oil SCENE=S2 VIEW=height MODEL=assets/model.obj' \
	  'make benchmark RESOLUTION=1920x1080 FRAMES=600' \
	  'ビルド先は BUILD_DIR=build、構成は CONFIG=Debug または Release、並列数は JOBS=8 で指定できます。'

build-debug: override CONFIG = Debug
build-release record-quality benchmark: override CONFIG = Release

cmake_options = $(if $(CONFIG),-DCMAKE_BUILD_TYPE="$(CONFIG)") \
                $(if $(GPU_TESTS),-DBUILD_TESTING=ON -DRENDERER_GPU_TESTS="$(GPU_TESTS)")
build build-debug build-release:
	cmake -S . -B "$(build_dir)" $(strip $(cmake_options))
	cmake --build "$(build_dir)" --parallel "$(JOBS)"

run run-gbuffer run-oil: build
record-quality benchmark: build-release

run-gbuffer run-oil record-quality benchmark: SCENE = S1
run-oil record-quality benchmark: METHOD = B0
record-quality benchmark: RESOLUTION = 1280x720
record-quality: override MODE = quality
record-quality: export VK_LAYER_ENABLES = VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT
benchmark: override MODE = performance
record-quality benchmark: OUTPUT = $(BUILD_DIR)/runs/$(MODE)-$(shell date "+%Y%m%d-%H%M%S-$$$$")

option = $(if $(2),--$(1) "$(2)")
run_options = $(call option,mode,$(MODE)) $(call option,scene,$(SCENE)) \
              $(call option,method,$(METHOD)) $(call option,view,$(VIEW)) \
              $(call option,resolution,$(RESOLUTION)) $(call option,frames,$(FRAMES)) \
              $(call option,start-frame,$(START_FRAME)) $(call option,seed,$(SEED)) \
              $(if $(filter 1 yes true ON,$(NO_BOARD)),--no-board) \
              $(call option,light-frame,$(LIGHT_FRAME)) $(call option,cut-frame,$(CUT_FRAME)) \
              $(call option,brush-width,$(BRUSH_WIDTH)) $(call option,relief,$(RELIEF)) \
              $(call option,gloss,$(GLOSS)) $(call option,paint-angle,$(PAINT_ANGLE)) \
              $(call option,capture,$(CAPTURE))

run run-gbuffer run-oil record-quality benchmark:
	"$(build_dir)/app" $(strip $(run_options)) $(call option,output,$(OUTPUT)) $(if $(MODEL),-- "$(MODEL)")

test: build
	ctest --test-dir "$(build_dir)" --output-on-failure --no-tests=error $(CTEST_ARGS)

# Keep the GPU test option out of the normal CMake cache.
test-gpu:
	$(MAKE) test BUILD_DIR="$(BUILD_DIR)/verify" CONFIG="$(or $(CONFIG),Debug)" GPU_TESTS=ON CTEST_ARGS="-L gpu"

validate-shaders: build
	@set -e; for shader in "$(build_dir)"/shaders/compiled/*.spv; do \
	  echo "spirv-val $$shader"; \
	  spirv-val --target-env vulkan1.1 "$$shader"; \
	done

verify:
	$(MAKE) test validate-shaders BUILD_DIR="$(BUILD_DIR)/verify" CONFIG=Debug GPU_TESTS=ON
	$(MAKE) test validate-shaders BUILD_DIR="$(BUILD_DIR)/verify" CONFIG=Release GPU_TESTS=ON
