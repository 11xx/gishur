CC ?= cc
AR ?= ar
NM ?= nm
CC_GCC ?= gcc
CC_CLANG ?= clang
CXX_GXX ?= g++
CXX_CLANGXX ?= clang++
PYTHON ?= python3
PKG_CONFIG ?= pkg-config

BUILD_DIR := build
VERSION := $(shell cat VERSION)

PREFIX ?= $(HOME)/.local
LIBDIR ?= $(PREFIX)/lib
INCLUDEDIR ?= $(PREFIX)/include
PKGCONFIGDIR ?= $(LIBDIR)/pkgconfig

IS_CLANG := $(findstring clang,$(shell $(CC) --version 2>/dev/null | head -n 1))

C11_COMMON_FLAGS := -std=c11 -ffp-contract=off \
	-Wall -Wextra -Wpedantic -Wshadow -Wconversion \
	-Wstrict-prototypes -Wmissing-prototypes -Wmissing-variable-declarations \
	-Wvla -Wundef -Wcast-qual -Wwrite-strings -Wformat=2 -Wimplicit-fallthrough \
	-Werror

C11_GCC_FLAGS := $(C11_COMMON_FLAGS)
C11_CLANG_FLAGS := $(C11_COMMON_FLAGS) -Wcomma

CPP26_FLAGS := -std=c++26 -Wall -Wextra -Wpedantic -Werror

INC_FLAGS := -Iinclude -I.
BASE_DEFINE := -DGISHUR_BASE_PREFIX=gishur_base_
LIB_CFLAGS := $(strip $(CFLAGS) $(C11_COMMON_FLAGS) $(if $(IS_CLANG),-Wcomma) -O2 $(INC_FLAGS) $(BASE_DEFINE))

LIB_SRCS := suhush/suhush.c src/gishur.c src/gishur_cache.c src/gishur_hit.c src/gishur_solve.c src/gishur_tracks.c
SUHUSH_FULL_SRCS := suhush/suhush.c suhush/text.c
LIB_HEADERS := include/gishur.h src/gishur_private.h \
	suhush/suhush.h suhush/arena.h suhush/checked.h suhush/mem.h suhush/prefix.h suhush/text.h suhush/utf8.h
LIB_OBJ_DIR := $(BUILD_DIR)/obj
LIB_OBJS := $(patsubst %.c,$(LIB_OBJ_DIR)/%.o,$(LIB_SRCS))
UNITY_SRC := gishur_unity.c

.PHONY: FORCE all lib install check check-style check-install clean \
	test-c11-gcc test-c11-clang test-cpp26-gxx test-cpp26-clangxx \
	test-asan test-wasm32 test-unity test-qual

all: $(BUILD_DIR)/libgishur.a $(BUILD_DIR)/gishur.pc

lib: all

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

$(LIB_OBJ_DIR)/%.o: %.c $(LIB_HEADERS)
	@mkdir -p $(dir $@)
	$(CC) $(LIB_CFLAGS) -c $< -o $@

$(BUILD_DIR)/libgishur.a: $(LIB_OBJS) | $(BUILD_DIR)
	rm -f $@
	$(AR) rcs $@ $^

# Install paths may change between build and install invocations.
PC_LIBDIR = $(patsubst $(PREFIX)/%,$${prefix}/%,$(LIBDIR))
PC_INCLUDEDIR = $(patsubst $(PREFIX)/%,$${prefix}/%,$(INCLUDEDIR))
$(BUILD_DIR)/gishur.pc: gishur.pc.in VERSION FORCE | $(BUILD_DIR)
	sed -e 's|@PREFIX@|$(PREFIX)|g' \
	    -e 's|@LIBDIR@|$(PC_LIBDIR)|g' \
	    -e 's|@INCLUDEDIR@|$(PC_INCLUDEDIR)|g' \
	    -e 's|@VERSION@|$(VERSION)|g' "$<" > "$@"

install: $(BUILD_DIR)/libgishur.a $(BUILD_DIR)/gishur.pc
	install -d "$(DESTDIR)$(INCLUDEDIR)" "$(DESTDIR)$(LIBDIR)" "$(DESTDIR)$(PKGCONFIGDIR)"
	install -m 644 include/gishur.h "$(DESTDIR)$(INCLUDEDIR)/gishur.h"
	install -m 644 $(BUILD_DIR)/libgishur.a "$(DESTDIR)$(LIBDIR)/libgishur.a"
	install -m 644 $(BUILD_DIR)/gishur.pc "$(DESTDIR)$(PKGCONFIGDIR)/gishur.pc"

test-c11-gcc: | $(BUILD_DIR)
	$(CC_GCC) $(C11_GCC_FLAGS) -O0 $(INC_FLAGS) $(BASE_DEFINE) \
		$(SUHUSH_FULL_SRCS) tests/test_suhush.c -o $(BUILD_DIR)/test_suhush_gcc_o0
	$(BUILD_DIR)/test_suhush_gcc_o0
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) \
		$(SUHUSH_FULL_SRCS) tests/test_suhush.c -o $(BUILD_DIR)/test_suhush_gcc_o2
	$(BUILD_DIR)/test_suhush_gcc_o2
	$(CC_GCC) $(C11_GCC_FLAGS) -O0 $(INC_FLAGS) $(BASE_DEFINE) \
		$(LIB_SRCS) tests/test_core.c -o $(BUILD_DIR)/test_core_gcc_o0
	$(BUILD_DIR)/test_core_gcc_o0
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) \
		$(LIB_SRCS) tests/test_core.c -o $(BUILD_DIR)/test_core_gcc_o2
	$(BUILD_DIR)/test_core_gcc_o2
	$(CC_GCC) $(C11_GCC_FLAGS) -O0 $(INC_FLAGS) $(BASE_DEFINE) \
		$(LIB_SRCS) tests/test_fuzz_invariants.c -lm -o $(BUILD_DIR)/test_fuzz_gcc_o0
	$(BUILD_DIR)/test_fuzz_gcc_o0
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) \
		$(LIB_SRCS) tests/test_fuzz_invariants.c -lm -o $(BUILD_DIR)/test_fuzz_gcc_o2
	$(BUILD_DIR)/test_fuzz_gcc_o2
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) -DSUHUSH_PREFIX=suhush_ -c \
		suhush/suhush.c -o $(BUILD_DIR)/suhush_standalone_gcc.o
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) -DSUHUSH_PREFIX=suhush_ -c \
		suhush/text.c -o $(BUILD_DIR)/suhush_text_standalone_gcc.o
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) -c \
		suhush/suhush.c -o $(BUILD_DIR)/suhush_gishur_gcc.o
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) -c \
		suhush/text.c -o $(BUILD_DIR)/suhush_text_gishur_gcc.o
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) \
		$(BUILD_DIR)/suhush_standalone_gcc.o $(BUILD_DIR)/suhush_text_standalone_gcc.o \
		$(BUILD_DIR)/suhush_gishur_gcc.o $(BUILD_DIR)/suhush_text_gishur_gcc.o tests/test_suhush.c \
		-o $(BUILD_DIR)/test_dual_prefix_gcc
	$(BUILD_DIR)/test_dual_prefix_gcc

test-c11-clang: | $(BUILD_DIR)
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O0 $(INC_FLAGS) $(BASE_DEFINE) \
		$(SUHUSH_FULL_SRCS) tests/test_suhush.c -o $(BUILD_DIR)/test_suhush_clang_o0
	$(BUILD_DIR)/test_suhush_clang_o0
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) \
		$(SUHUSH_FULL_SRCS) tests/test_suhush.c -o $(BUILD_DIR)/test_suhush_clang_o2
	$(BUILD_DIR)/test_suhush_clang_o2
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O0 $(INC_FLAGS) $(BASE_DEFINE) \
		$(LIB_SRCS) tests/test_core.c -o $(BUILD_DIR)/test_core_clang_o0
	$(BUILD_DIR)/test_core_clang_o0
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) \
		$(LIB_SRCS) tests/test_core.c -o $(BUILD_DIR)/test_core_clang_o2
	$(BUILD_DIR)/test_core_clang_o2
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O0 $(INC_FLAGS) $(BASE_DEFINE) \
		$(LIB_SRCS) tests/test_fuzz_invariants.c -lm -o $(BUILD_DIR)/test_fuzz_clang_o0
	$(BUILD_DIR)/test_fuzz_clang_o0
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) \
		$(LIB_SRCS) tests/test_fuzz_invariants.c -lm -o $(BUILD_DIR)/test_fuzz_clang_o2
	$(BUILD_DIR)/test_fuzz_clang_o2
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O2 $(INC_FLAGS) -DSUHUSH_PREFIX=suhush_ -c \
		suhush/suhush.c -o $(BUILD_DIR)/suhush_standalone_clang.o
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O2 $(INC_FLAGS) -DSUHUSH_PREFIX=suhush_ -c \
		suhush/text.c -o $(BUILD_DIR)/suhush_text_standalone_clang.o
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) -c \
		suhush/suhush.c -o $(BUILD_DIR)/suhush_gishur_clang.o
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) -c \
		suhush/text.c -o $(BUILD_DIR)/suhush_text_gishur_clang.o
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) \
		$(BUILD_DIR)/suhush_standalone_clang.o $(BUILD_DIR)/suhush_text_standalone_clang.o \
		$(BUILD_DIR)/suhush_gishur_clang.o $(BUILD_DIR)/suhush_text_gishur_clang.o tests/test_suhush.c \
		-o $(BUILD_DIR)/test_dual_prefix_clang
	$(BUILD_DIR)/test_dual_prefix_clang

test-unity: | $(BUILD_DIR)
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) \
		$(UNITY_SRC) tests/test_core.c -o $(BUILD_DIR)/test_unity_gcc
	$(BUILD_DIR)/test_unity_gcc
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) \
		$(UNITY_SRC) tests/test_core.c -o $(BUILD_DIR)/test_unity_clang
	$(BUILD_DIR)/test_unity_clang
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) \
		$(UNITY_SRC) tests/test_fuzz_invariants.c -lm -o $(BUILD_DIR)/test_unity_fuzz_gcc
	$(BUILD_DIR)/test_unity_fuzz_gcc
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) \
		$(UNITY_SRC) tests/test_fuzz_invariants.c -lm -o $(BUILD_DIR)/test_unity_fuzz_clang
	$(BUILD_DIR)/test_unity_fuzz_clang

test-cpp26-gxx: | $(BUILD_DIR)
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) -c \
		$(UNITY_SRC) -o $(BUILD_DIR)/gishur_gcc.o
	$(CXX_GXX) $(CPP26_FLAGS) -O2 -Iinclude -c \
		tests/test_cpp26.cpp -o $(BUILD_DIR)/test_cpp26_gxx.o
	$(CXX_GXX) $(BUILD_DIR)/gishur_gcc.o $(BUILD_DIR)/test_cpp26_gxx.o \
		-o $(BUILD_DIR)/test_cpp26_gxx
	$(BUILD_DIR)/test_cpp26_gxx

test-cpp26-clangxx: | $(BUILD_DIR)
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O2 $(INC_FLAGS) $(BASE_DEFINE) -c \
		$(UNITY_SRC) -o $(BUILD_DIR)/gishur_clang.o
	$(CXX_CLANGXX) $(CPP26_FLAGS) -O2 -Iinclude -c \
		tests/test_cpp26.cpp -o $(BUILD_DIR)/test_cpp26_clangxx.o
	$(CXX_CLANGXX) $(BUILD_DIR)/gishur_clang.o $(BUILD_DIR)/test_cpp26_clangxx.o \
		-o $(BUILD_DIR)/test_cpp26_clangxx
	$(BUILD_DIR)/test_cpp26_clangxx

test-asan: | $(BUILD_DIR)
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
		$(INC_FLAGS) $(BASE_DEFINE) $(SUHUSH_FULL_SRCS) tests/test_suhush.c -o $(BUILD_DIR)/test_suhush_asan
	$(BUILD_DIR)/test_suhush_asan
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
		$(INC_FLAGS) $(BASE_DEFINE) $(LIB_SRCS) tests/test_core.c -o $(BUILD_DIR)/test_core_asan
	$(BUILD_DIR)/test_core_asan
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
		$(INC_FLAGS) $(BASE_DEFINE) $(LIB_SRCS) tests/test_fuzz_invariants.c -lm -o $(BUILD_DIR)/test_fuzz_asan
	$(BUILD_DIR)/test_fuzz_asan
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
		$(INC_FLAGS) $(BASE_DEFINE) -c $(UNITY_SRC) -o $(BUILD_DIR)/gishur_asan.o
	$(CXX_CLANGXX) $(CPP26_FLAGS) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
		-Iinclude -c tests/test_cpp26.cpp -o $(BUILD_DIR)/test_cpp26_asan.o
	$(CXX_CLANGXX) -fsanitize=address,undefined $(BUILD_DIR)/gishur_asan.o $(BUILD_DIR)/test_cpp26_asan.o \
		-o $(BUILD_DIR)/test_cpp26_asan
	$(BUILD_DIR)/test_cpp26_asan

test-wasm32: | $(BUILD_DIR)
	$(CC_CLANG) --target=wasm32 -O2 -ffreestanding -nostdlib \
		-Wl,--no-entry -Wl,--export-all \
		$(C11_CLANG_FLAGS) $(INC_FLAGS) $(BASE_DEFINE) \
		$(LIB_SRCS) tests/test_wasm32.c -o $(BUILD_DIR)/gishur_test.wasm
	$(PYTHON) scripts/check_wasm.py $(BUILD_DIR)/gishur_test.wasm
	$(PYTHON) tests/qual/wasm_budget/check_wasm_budget.py \
		--profile tests/qual/wasm_budget/profiles/gishur_standalone.json \
		$(BUILD_DIR)/gishur_test.wasm
	@if command -v node >/dev/null 2>&1; then \
		node -e 'const fs=require("fs");const m=new WebAssembly.Module(fs.readFileSync("$(BUILD_DIR)/gishur_test.wasm"));const i=new WebAssembly.Instance(m,{});const rc=i.exports.wasm_run_smoke();const w=i.exports.wasm_last_box_width();console.log("wasm32 runtime smoke: rc="+rc+" width="+w);if(rc!==0||Math.abs(w-258)>1e-3)process.exit(1);'; \
	fi
	$(CC_CLANG) --target=wasm32 -O2 -ffreestanding -nostdlib \
		-Wl,--no-entry -Wl,--export-all \
		$(C11_CLANG_FLAGS) $(INC_FLAGS) -DSUHUSH_PREFIX=suhush_ \
		$(SUHUSH_FULL_SRCS) -o $(BUILD_DIR)/suhush_text.wasm
	$(PYTHON) scripts/check_wasm.py $(BUILD_DIR)/suhush_text.wasm
	@if command -v node >/dev/null 2>&1; then \
		node -e 'const fs=require("fs");const m=new WebAssembly.Module(fs.readFileSync("$(BUILD_DIR)/suhush_text.wasm"));const i=new WebAssembly.Instance(m,{});const mem=new Uint8Array(i.exports.memory.buffer);const base=i.exports.__heap_base.value;const b=new TextEncoder().encode("hi \u0e1c\u0e39\u0e49 \ud83c\udde7\ud83c\uddf7");mem.set(b,base);const g=i.exports.suhush_grapheme_next(base,b.length,3);const w=i.exports.suhush_word_next(base,b.length,2);console.log("wasm32 suhush_text smoke: g="+g+" w="+w);if(g!==12||w!==12)process.exit(1);'; \
	fi

test-qual: | $(BUILD_DIR)
	$(CC_CLANG) --target=wasm32 -nostdlib -ffreestanding -mbulk-memory -Os -fno-ident \
		$(C11_CLANG_FLAGS) -c tests/qual/wasm_budget/freestanding_probe.c -o $(BUILD_DIR)/qual_probe.o
	wasm-ld --no-entry --strip-all --export-memory -z stack-size=65536 \
		--export=probe_layout_row --export=probe_box_x --export=probe_boxes_ptr \
		$(BUILD_DIR)/qual_probe.o -o $(BUILD_DIR)/qual_probe.wasm
	$(PYTHON) tests/qual/wasm_budget/check_wasm_budget.py \
		--profile tests/qual/wasm_budget/profiles/gishur_standalone.json \
		$(BUILD_DIR)/qual_probe.wasm
	$(CC_CLANG) --target=wasm32 -nostdlib -ffreestanding -std=c11 -ffp-contract=off -Os -fno-builtin \
		-c tests/qual/wasm_budget/freestanding_bad_libcall.c -o $(BUILD_DIR)/qual_bad_libcall.o
	wasm-ld --no-entry --strip-all --allow-undefined --export=bad_libcall_entry \
		$(BUILD_DIR)/qual_bad_libcall.o -o $(BUILD_DIR)/qual_bad_libcall.wasm
	@if $(PYTHON) tests/qual/wasm_budget/check_wasm_budget.py \
		--profile tests/qual/wasm_budget/profiles/gishur_standalone.json \
		$(BUILD_DIR)/qual_bad_libcall.wasm >/dev/null 2>&1; then \
		echo "FAIL: bad-libcall negative WASM probe unexpectedly passed" >&2; \
		exit 1; \
	else \
		echo "OK: bad-libcall negative WASM probe rejected as expected"; \
	fi
	$(CXX_CLANGXX) $(CPP26_FLAGS) -x c++ -fsyntax-only tests/qual/clay_compat/clay_oracle.h
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
		$(INC_FLAGS) -Itests/qual/clay_compat $(BASE_DEFINE) \
		$(LIB_SRCS) tests/qual/clay_compat/gishur_oracle_impl.c tests/qual/clay_compat/clay_oracle.c \
		-o $(BUILD_DIR)/qual_clay_oracle_asan
	$(BUILD_DIR)/qual_clay_oracle_asan $(BUILD_DIR)/qual_clay_asan.tsv $(BUILD_DIR)/qual_clay_asan.json
	$(PYTHON) tests/qual/clay_compat/diff_oracle.py --tol 0.0 \
		--divergent-expected tests/qual/clay_compat/gishur_divergent_expected.tsv \
		tests/qual/clay_compat/golden.tsv $(BUILD_DIR)/qual_clay_asan.tsv
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) -Itests/qual/clay_compat $(BASE_DEFINE) \
		$(LIB_SRCS) tests/qual/clay_compat/gishur_oracle_impl.c tests/qual/clay_compat/clay_oracle.c \
		-o $(BUILD_DIR)/qual_clay_oracle_gcc
	$(BUILD_DIR)/qual_clay_oracle_gcc $(BUILD_DIR)/qual_clay_gcc.tsv $(BUILD_DIR)/qual_clay_gcc.json
	cmp -s $(BUILD_DIR)/qual_clay_asan.tsv $(BUILD_DIR)/qual_clay_gcc.tsv
	cmp -s $(BUILD_DIR)/qual_clay_asan.json $(BUILD_DIR)/qual_clay_gcc.json
	$(CXX_CLANGXX) $(CPP26_FLAGS) -x c++ -fsyntax-only tests/qual/dense_table/table_adapter.h
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
		$(INC_FLAGS) -Itests/qual/dense_table $(BASE_DEFINE) \
		$(LIB_SRCS) tests/qual/dense_table/gishur_table_impl.c tests/qual/dense_table/dense_table_bench.c \
		-lm -o $(BUILD_DIR)/qual_dense_table_asan
	$(BUILD_DIR)/qual_dense_table_asan --skip-timing
	$(CC_GCC) $(C11_GCC_FLAGS) -O2 $(INC_FLAGS) -Itests/qual/dense_table $(BASE_DEFINE) \
		$(LIB_SRCS) tests/qual/dense_table/gishur_table_impl.c tests/qual/dense_table/dense_table_bench.c \
		-lm -o $(BUILD_DIR)/qual_dense_table_gcc
	$(BUILD_DIR)/qual_dense_table_gcc
	$(CC_CLANG) $(C11_CLANG_FLAGS) -O2 $(INC_FLAGS) -Itests/qual/dense_table $(BASE_DEFINE) \
		$(LIB_SRCS) tests/qual/dense_table/gishur_table_impl.c tests/qual/dense_table/dense_table_bench.c \
		-lm -o $(BUILD_DIR)/qual_dense_table_clang
	$(BUILD_DIR)/qual_dense_table_clang

check-style:
	$(PYTHON) scripts/check_style.py
	@if command -v clang-format >/dev/null 2>&1; then \
		clang-format --dry-run -Werror include/*.h suhush/*.h suhush/*.c src/*.h src/*.c tests/*.c tests/*.cpp tests/qual/*/*.c tests/qual/*/*.h gishur_unity.c; \
	else \
		echo "NOTE: clang-format not found; skipped formatter dry-run"; \
	fi

check-install: $(BUILD_DIR)/libgishur.a | $(BUILD_DIR)
	NM="$(NM)" $(PYTHON) scripts/check_symbols.py $(BUILD_DIR)/libgishur.a
	@set -e; \
	rm -rf "$(BUILD_DIR)/stage-destdir" "$(BUILD_DIR)/stage-install" "$(BUILD_DIR)/stage-check"; \
	mkdir -p "$(BUILD_DIR)/stage-check"; \
	$(MAKE) --no-print-directory \
		PREFIX="/gishur-destdir" \
		LIBDIR="/gishur-destdir/lib64" \
		INCLUDEDIR="/gishur-destdir/headers" \
		PKGCONFIGDIR="/gishur-destdir/lib64/pkgconfig" \
		DESTDIR="$(CURDIR)/$(BUILD_DIR)/stage-destdir" \
		install; \
	test -f "$(BUILD_DIR)/stage-destdir/gishur-destdir/headers/gishur.h"; \
	test -f "$(BUILD_DIR)/stage-destdir/gishur-destdir/lib64/libgishur.a"; \
	test -f "$(BUILD_DIR)/stage-destdir/gishur-destdir/lib64/pkgconfig/gishur.pc"; \
	destdir_pcdir="$(CURDIR)/$(BUILD_DIR)/stage-destdir/gishur-destdir/lib64/pkgconfig"; \
	test "$$(PKG_CONFIG_PATH="$$destdir_pcdir" $(PKG_CONFIG) --variable=prefix gishur)" = "/gishur-destdir"; \
	test "$$(PKG_CONFIG_PATH="$$destdir_pcdir" $(PKG_CONFIG) --variable=libdir gishur)" = "/gishur-destdir/lib64"; \
	test "$$(PKG_CONFIG_PATH="$$destdir_pcdir" $(PKG_CONFIG) --variable=includedir gishur)" = "/gishur-destdir/headers"; \
	rm -rf "$(BUILD_DIR)/stage-destdir"; \
	stage_prefix="$(CURDIR)/$(BUILD_DIR)/stage-install"; \
	stage_pcdir="$$stage_prefix/lib/pkgconfig"; \
	$(MAKE) --no-print-directory \
		DESTDIR="" \
		PREFIX="$$stage_prefix" \
		LIBDIR="$$stage_prefix/lib" \
		INCLUDEDIR="$$stage_prefix/include" \
		PKGCONFIGDIR="$$stage_pcdir" \
		install; \
	test -f "$$stage_prefix/include/gishur.h"; \
	test -f "$$stage_prefix/lib/libgishur.a"; \
	test -f "$$stage_pcdir/gishur.pc"; \
	if find "$$stage_prefix" -name '*suhush*' | grep -q .; then \
		echo "FAIL: private suhush files installed under $$stage_prefix" >&2; \
		exit 1; \
	fi; \
	if [ "$$(find "$$stage_prefix/include" -type f | sort)" != "$$stage_prefix/include/gishur.h" ]; then \
		echo "FAIL: unexpected headers installed under $$stage_prefix/include" >&2; \
		exit 1; \
	fi; \
	if grep -q -- '-Werror' "$$stage_pcdir/gishur.pc"; then \
		echo "FAIL: gishur.pc must not contain -Werror" >&2; \
		exit 1; \
	fi; \
	test "$$(PKG_CONFIG_PATH="$$stage_pcdir" $(PKG_CONFIG) --modversion gishur)" = "$(VERSION)"; \
	test "$$(PKG_CONFIG_PATH="$$stage_pcdir" $(PKG_CONFIG) --variable=prefix gishur)" = "$$stage_prefix"; \
	test "$$(PKG_CONFIG_PATH="$$stage_pcdir" $(PKG_CONFIG) --variable=libdir gishur)" = "$$stage_prefix/lib"; \
	test "$$(PKG_CONFIG_PATH="$$stage_pcdir" $(PKG_CONFIG) --variable=includedir gishur)" = "$$stage_prefix/include"; \
	pc_flags="$$(PKG_CONFIG_PATH="$$stage_pcdir" $(PKG_CONFIG) --static --cflags --libs gishur)"; \
	case " $$pc_flags " in *-Werror*) \
		echo "FAIL: pkg-config flags contain -Werror: $$pc_flags" >&2; \
		exit 1;; \
	esac; \
	$(CC) -std=c11 -Wall -Wextra -Wpedantic -Werror tests/test_install_c11.c $$pc_flags \
		-o "$(BUILD_DIR)/stage-check/consumer_c11"; \
	"$(BUILD_DIR)/stage-check/consumer_c11"; \
	$(CXX_GXX) -std=c++26 -Wall -Wextra -Wpedantic -Werror tests/test_install_cpp26.cpp $$pc_flags \
		-o "$(BUILD_DIR)/stage-check/consumer_cpp26_gxx"; \
	"$(BUILD_DIR)/stage-check/consumer_cpp26_gxx"; \
	$(CXX_CLANGXX) -std=c++26 -Wall -Wextra -Wpedantic -Werror tests/test_install_cpp26.cpp $$pc_flags \
		-o "$(BUILD_DIR)/stage-check/consumer_cpp26_clangxx"; \
	"$(BUILD_DIR)/stage-check/consumer_cpp26_clangxx"; \
	$(MAKE) --no-print-directory PREFIX="$(PREFIX)" LIBDIR="$(LIBDIR)" INCLUDEDIR="$(INCLUDEDIR)" $(BUILD_DIR)/gishur.pc; \
	echo "OK: check-install passed ($$pc_flags)"

check: check-style test-c11-gcc test-c11-clang test-unity test-cpp26-gxx test-cpp26-clangxx test-asan test-wasm32 test-qual check-install
	@echo "ALL CHECKS PASSED"

clean:
	rm -rf $(BUILD_DIR)

FORCE:
