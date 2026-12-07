CC_GCC ?= gcc
CC_CLANG ?= clang
CXX_GXX ?= g++
CXX_CLANGXX ?= clang++
PYTHON ?= python3

BUILD_DIR := build

C11_COMMON_FLAGS := -std=c11 -ffp-contract=off \
	-Wall -Wextra -Wpedantic -Wshadow -Wconversion \
	-Wstrict-prototypes -Wmissing-prototypes -Wmissing-variable-declarations \
	-Wvla -Wundef -Wcast-qual -Wwrite-strings -Wformat=2 -Wimplicit-fallthrough \
	-Werror

C11_GCC_FLAGS := $(C11_COMMON_FLAGS)
C11_CLANG_FLAGS := $(C11_COMMON_FLAGS) -Wcomma

CPP26_FLAGS := -std=c++26 -Wall -Wextra -Wpedantic -Werror

INC_FLAGS := -Iinclude -I.
BASE_DEFINE := -DLYT0_BASE_PREFIX=lyt0_base_

LIB_SRCS := base/base.c src/layout0.c src/layout0_cache.c src/layout0_solve.c src/layout0_tracks.c
UNITY_SRC := layout0_unity.c

.PHONY: all check check-style clean \
	test-c11-gcc test-c11-clang test-cpp26-gxx test-cpp26-clangxx \
	test-asan test-wasm32 test-unity test-qual

all: check

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

test-c11-gcc: | $(BUILD_DIR)
	$(CC_GCC) $(C11_GCC_FLAGS) -O0 $(INC_FLAGS) $(BASE_DEFINE) \
		base/base.c tests/test_base.c -o $(BUILD_DIR)/test_base_gcc_o0
	$(BUILD_DIR)/test_base_gcc_o0
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) \
		base/base.c tests/test_base.c -o $(BUILD_DIR)/test_base_gcc_o2
	$(BUILD_DIR)/test_base_gcc_o2
	$(CC_GCC) $(C11_GCC_FLAGS) -O0 $(INC_FLAGS) $(BASE_DEFINE) \
		$(LIB_SRCS) tests/test_core.c -o $(BUILD_DIR)/test_core_gcc_o0
	$(BUILD_DIR)/test_core_gcc_o0
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) \
		$(LIB_SRCS) tests/test_core.c -o $(BUILD_DIR)/test_core_gcc_o2
	$(BUILD_DIR)/test_core_gcc_o2
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) -DCBASE0_PREFIX=cbase0_ -c \
		base/base.c -o $(BUILD_DIR)/base_cbase0_gcc.o
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) -c \
		base/base.c -o $(BUILD_DIR)/base_lyt0_gcc.o
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) \
		$(BUILD_DIR)/base_cbase0_gcc.o $(BUILD_DIR)/base_lyt0_gcc.o tests/test_base.c \
		-o $(BUILD_DIR)/test_dual_prefix_gcc
	$(BUILD_DIR)/test_dual_prefix_gcc

test-c11-clang: | $(BUILD_DIR)
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O0 $(INC_FLAGS) $(BASE_DEFINE) \
		base/base.c tests/test_base.c -o $(BUILD_DIR)/test_base_clang_o0
	$(BUILD_DIR)/test_base_clang_o0
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) \
		base/base.c tests/test_base.c -o $(BUILD_DIR)/test_base_clang_o2
	$(BUILD_DIR)/test_base_clang_o2
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O0 $(INC_FLAGS) $(BASE_DEFINE) \
		$(LIB_SRCS) tests/test_core.c -o $(BUILD_DIR)/test_core_clang_o0
	$(BUILD_DIR)/test_core_clang_o0
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) \
		$(LIB_SRCS) tests/test_core.c -o $(BUILD_DIR)/test_core_clang_o2
	$(BUILD_DIR)/test_core_clang_o2
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O2 $(INC_FLAGS) -DCBASE0_PREFIX=cbase0_ -c \
		base/base.c -o $(BUILD_DIR)/base_cbase0_clang.o
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) -c \
		base/base.c -o $(BUILD_DIR)/base_lyt0_clang.o
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) \
		$(BUILD_DIR)/base_cbase0_clang.o $(BUILD_DIR)/base_lyt0_clang.o tests/test_base.c \
		-o $(BUILD_DIR)/test_dual_prefix_clang
	$(BUILD_DIR)/test_dual_prefix_clang

test-unity: | $(BUILD_DIR)
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) \
		$(UNITY_SRC) tests/test_core.c -o $(BUILD_DIR)/test_unity_gcc
	$(BUILD_DIR)/test_unity_gcc
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) \
		$(UNITY_SRC) tests/test_core.c -o $(BUILD_DIR)/test_unity_clang
	$(BUILD_DIR)/test_unity_clang

test-cpp26-gxx: | $(BUILD_DIR)
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) -c \
		$(UNITY_SRC) -o $(BUILD_DIR)/layout0_gcc.o
	$(CXX_GXX) $(CPP26_FLAGS) -O2 -Iinclude -c \
		tests/test_cpp26.cpp -o $(BUILD_DIR)/test_cpp26_gxx.o
	$(CXX_GXX) $(BUILD_DIR)/layout0_gcc.o $(BUILD_DIR)/test_cpp26_gxx.o \
		-o $(BUILD_DIR)/test_cpp26_gxx
	$(BUILD_DIR)/test_cpp26_gxx

test-cpp26-clangxx: | $(BUILD_DIR)
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) -c \
		$(UNITY_SRC) -o $(BUILD_DIR)/layout0_clang.o
	$(CXX_CLANGXX) $(CPP26_FLAGS) -O2 -Iinclude -c \
		tests/test_cpp26.cpp -o $(BUILD_DIR)/test_cpp26_clangxx.o
	$(CXX_CLANGXX) $(BUILD_DIR)/layout0_clang.o $(BUILD_DIR)/test_cpp26_clangxx.o \
		-o $(BUILD_DIR)/test_cpp26_clangxx
	$(BUILD_DIR)/test_cpp26_clangxx

test-asan: | $(BUILD_DIR)
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
		$(INC_FLAGS) $(BASE_DEFINE) base/base.c tests/test_base.c -o $(BUILD_DIR)/test_base_asan
	$(BUILD_DIR)/test_base_asan
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
		$(INC_FLAGS) $(BASE_DEFINE) $(LIB_SRCS) tests/test_core.c -o $(BUILD_DIR)/test_core_asan
	$(BUILD_DIR)/test_core_asan
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
		$(INC_FLAGS) $(BASE_DEFINE) -c $(UNITY_SRC) -o $(BUILD_DIR)/layout0_asan.o
	$(CXX_CLANGXX) $(CPP26_FLAGS) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
		-Iinclude -c tests/test_cpp26.cpp -o $(BUILD_DIR)/test_cpp26_asan.o
	$(CXX_CLANGXX) -fsanitize=address,undefined $(BUILD_DIR)/layout0_asan.o $(BUILD_DIR)/test_cpp26_asan.o \
		-o $(BUILD_DIR)/test_cpp26_asan
	$(BUILD_DIR)/test_cpp26_asan

test-wasm32: | $(BUILD_DIR)
	$(CC_CLANG) --target=wasm32 -O2 -ffreestanding -nostdlib \
		-Wl,--no-entry -Wl,--export-all \
		$(C11_CLANG_FLAGS) $(INC_FLAGS) $(BASE_DEFINE) \
		$(LIB_SRCS) tests/test_wasm32.c -o $(BUILD_DIR)/layout0_test.wasm
	$(PYTHON) scripts/check_wasm.py $(BUILD_DIR)/layout0_test.wasm
	$(PYTHON) tests/qual/wasm_budget/check_wasm_budget.py \
		--profile tests/qual/wasm_budget/profiles/layout0_standalone.json \
		$(BUILD_DIR)/layout0_test.wasm
	@if command -v node >/dev/null 2>&1; then \
		node -e 'const fs=require("fs");const m=new WebAssembly.Module(fs.readFileSync("$(BUILD_DIR)/layout0_test.wasm"));const i=new WebAssembly.Instance(m,{});const rc=i.exports.wasm_run_smoke();const w=i.exports.wasm_last_box_width();console.log("wasm32 runtime smoke: rc="+rc+" width="+w);if(rc!==0||Math.abs(w-258)>1e-3)process.exit(1);'; \
	fi

test-qual: | $(BUILD_DIR)
	$(CC_CLANG) --target=wasm32 -nostdlib -ffreestanding -mbulk-memory -Os -fno-ident \
		$(C11_CLANG_FLAGS) -c tests/qual/wasm_budget/freestanding_probe.c -o $(BUILD_DIR)/qual_probe.o
	wasm-ld --no-entry --strip-all --export-memory -z stack-size=65536 \
		--export=probe_layout_row --export=probe_box_x --export=probe_boxes_ptr \
		$(BUILD_DIR)/qual_probe.o -o $(BUILD_DIR)/qual_probe.wasm
	$(PYTHON) tests/qual/wasm_budget/check_wasm_budget.py \
		--profile tests/qual/wasm_budget/profiles/layout0_standalone.json \
		$(BUILD_DIR)/qual_probe.wasm
	$(CC_CLANG) --target=wasm32 -nostdlib -ffreestanding -std=c11 -ffp-contract=off -Os -fno-builtin \
		-c tests/qual/wasm_budget/freestanding_bad_libcall.c -o $(BUILD_DIR)/qual_bad_libcall.o
	wasm-ld --no-entry --strip-all --allow-undefined --export=bad_libcall_entry \
		$(BUILD_DIR)/qual_bad_libcall.o -o $(BUILD_DIR)/qual_bad_libcall.wasm
	@if $(PYTHON) tests/qual/wasm_budget/check_wasm_budget.py \
		--profile tests/qual/wasm_budget/profiles/layout0_standalone.json \
		$(BUILD_DIR)/qual_bad_libcall.wasm >/dev/null 2>&1; then \
		echo "FAIL: bad-libcall negative WASM probe unexpectedly passed" >&2; \
		exit 1; \
	else \
		echo "OK: bad-libcall negative WASM probe rejected as expected"; \
	fi
	$(CXX_CLANGXX) $(CPP26_FLAGS) -x c++ -fsyntax-only tests/qual/clay_compat/clay_oracle.h
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
		$(INC_FLAGS) -Itests/qual/clay_compat $(BASE_DEFINE) \
		$(LIB_SRCS) tests/qual/clay_compat/layout0_oracle_impl.c tests/qual/clay_compat/clay_oracle.c \
		-o $(BUILD_DIR)/qual_clay_oracle_asan
	$(BUILD_DIR)/qual_clay_oracle_asan $(BUILD_DIR)/qual_clay_asan.tsv $(BUILD_DIR)/qual_clay_asan.json
	$(PYTHON) tests/qual/clay_compat/diff_oracle.py --tol 0.0 \
		--divergent-expected tests/qual/clay_compat/layout0_divergent_expected.tsv \
		tests/qual/clay_compat/golden.tsv $(BUILD_DIR)/qual_clay_asan.tsv
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) -Itests/qual/clay_compat $(BASE_DEFINE) \
		$(LIB_SRCS) tests/qual/clay_compat/layout0_oracle_impl.c tests/qual/clay_compat/clay_oracle.c \
		-o $(BUILD_DIR)/qual_clay_oracle_gcc
	$(BUILD_DIR)/qual_clay_oracle_gcc $(BUILD_DIR)/qual_clay_gcc.tsv $(BUILD_DIR)/qual_clay_gcc.json
	cmp -s $(BUILD_DIR)/qual_clay_asan.tsv $(BUILD_DIR)/qual_clay_gcc.tsv
	cmp -s $(BUILD_DIR)/qual_clay_asan.json $(BUILD_DIR)/qual_clay_gcc.json
	$(CXX_CLANGXX) $(CPP26_FLAGS) -x c++ -fsyntax-only tests/qual/dense_table/table_adapter.h
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
		$(INC_FLAGS) -Itests/qual/dense_table $(BASE_DEFINE) \
		$(LIB_SRCS) tests/qual/dense_table/layout0_table_impl.c tests/qual/dense_table/dense_table_bench.c \
		-lm -o $(BUILD_DIR)/qual_dense_table_asan
	$(BUILD_DIR)/qual_dense_table_asan --skip-timing
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) -Itests/qual/dense_table $(BASE_DEFINE) \
		$(LIB_SRCS) tests/qual/dense_table/layout0_table_impl.c tests/qual/dense_table/dense_table_bench.c \
		-lm -o $(BUILD_DIR)/qual_dense_table_gcc
	$(BUILD_DIR)/qual_dense_table_gcc
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O2 $(INC_FLAGS) -Itests/qual/dense_table $(BASE_DEFINE) \
		$(LIB_SRCS) tests/qual/dense_table/layout0_table_impl.c tests/qual/dense_table/dense_table_bench.c \
		-lm -o $(BUILD_DIR)/qual_dense_table_clang
	$(BUILD_DIR)/qual_dense_table_clang

check-style:
	$(PYTHON) scripts/check_style.py
	@if command -v clang-format >/dev/null 2>&1; then \
		clang-format --dry-run -Werror include/*.h base/*.h base/*.c src/*.h src/*.c tests/*.c tests/*.cpp tests/qual/*/*.c tests/qual/*/*.h layout0_unity.c; \
	else \
		echo "NOTE: clang-format not found; skipped formatter dry-run"; \
	fi

check: check-style test-c11-gcc test-c11-clang test-unity test-cpp26-gxx test-cpp26-clangxx test-asan test-wasm32 test-qual
	@echo "ALL CHECKS PASSED"

clean:
	rm -rf $(BUILD_DIR)
