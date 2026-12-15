ENGINE := .
include kern/select.mk
KERN_DIR := build/kern
KERN_MODULES := kern/glass.ksm kern/map.ksm kern/map.inc kern/scalar.hpp
KERN_ROOT ?= ../../kern
KERN_INPUT := $(sort $(wildcard kern/*.kn kern/scalar/*.kn)) kern/compile.py kern/numeric/build.py kern/numeric/map.py kern/numeric/scalar.py
KERN_CFLAGS := -O2 -fPIC -fvisibility=hidden -Wall -Wextra -Werror
KERN_CXXFLAGS := $(KERN_CFLAGS) -std=c++23 -Icrates/glass-ffi/include
KERN_RUNTIME := $(addprefix $(KERN_DIR)/,glass-host.o glass-bridge.o map-host.o map-bridge.o map-aot.o)
KERN_MODEL := $(KERN_DIR)/dispatch.o $(KERN_DIR)/scalar.o $(KERN_RUNTIME)
ifeq ($(MODEL_BACKEND),kern)
MODEL_OBJS := $(KERN_MODEL)
test: kern-test
endif

# A switch in either direction has to relink an existing plugin.
MODEL_STAMP := $(KERN_DIR)/backend-$(MODEL_BACKEND)
$(MODEL_STAMP): | $(KERN_DIR)
	rm -f $(KERN_DIR)/backend-kern $(KERN_DIR)/backend-rust
	touch $@

.PHONY: kern-objects
kern-objects: $(MODEL_OBJS)

$(KERN_DIR):
	mkdir -p $@

$(KERN_DIR)/glass.h $(KERN_DIR)/map.h: $(KERN_DIR)/%.h: kern/%.ksm kern/checksums $(KERN_INPUT) | $(KERN_DIR)
	sha256sum -c --quiet kern/checksums
	@echo "#define NUMERIC_STORAGE $$(od -An -tu4 -j8 -N4 $<)" >$@.new
	@echo "#define NUMERIC_ENTRY $$(od -An -tu4 -j12 -N4 $<)" >>$@.new
	@mv $@.new $@

# Independent KSM1 streams use disjoint private symbols.
STREAM_FLAGS = -include $(KERN_DIR)/$*.h $(foreach name,run enter read write,-Dnumeric_$(name)=$*_$(name))
$(KERN_DIR)/%-bridge.o: kern/numeric/bridge.S $(KERN_DIR)/%.h kern/%.ksm
	$(CC) -fPIC $(STREAM_FLAGS) -DNUMERIC_MODULE='"kern/$*.ksm"' -c $< -o $@

$(KERN_DIR)/%-host.o: kern/numeric/host.c $(KERN_DIR)/%.h
	$(CC) $(KERN_CFLAGS) $(STREAM_FLAGS) -c $< -o $@

$(KERN_DIR)/map-aot.o: kern/map.c kern/map.inc $(KERN_DIR)/map.h
	$(CC) $(KERN_CFLAGS) -O3 -ffp-contract=off -fno-math-errno -c $< -o $@

$(KERN_DIR)/dispatch.o $(KERN_DIR)/strict.o: kern/dispatch.cpp kern/scalar.h kern/operations.inc crates/glass-ffi/include/glass_ffi.h | $(KERN_DIR)
	$(CXX) $(KERN_CXXFLAGS) $(if $(findstring strict,$@),-DVETRO_TEST_KERN) -c $< -o $@

SCALAR_FLAGS := -O3 -ffp-contract=off -fno-math-errno -fno-plt -mavx2 -mfma -mprefer-vector-width=128
$(KERN_DIR)/scalar.o $(KERN_DIR)/scalar-test.o: kern/scalar.cpp kern/scalar.hpp kern/scalar.h crates/glass-ffi/include/glass_ffi.h $(KERN_DIR)/glass.h | $(KERN_DIR)
	$(CXX) $(KERN_CXXFLAGS) $(SCALAR_FLAGS) $(if $(findstring scalar-test,$@),-DVETRO_TEST_KERN) -c $< -o $@

.PHONY: kern-rebuild kern-verify kern-test
kern-rebuild: | $(KERN_DIR)
	python3 kern/compile.py $(KERN_ROOT)/slop $(KERN_DIR)
	mv $(KERN_DIR)/glass.ksm $(KERN_DIR)/map.ksm $(KERN_DIR)/map.inc $(KERN_DIR)/scalar.hpp kern/
	sha256sum $(KERN_INPUT) $(KERN_MODULES) >kern/checksums

kern-verify: | $(KERN_DIR)
	sha256sum -c --quiet kern/checksums
	python3 kern/compile.py $(KERN_ROOT)/slop $(KERN_DIR)
	cmp $(KERN_DIR)/glass.ksm kern/glass.ksm
	cmp $(KERN_DIR)/map.ksm kern/map.ksm
	cmp $(KERN_DIR)/map.inc kern/map.inc
	cmp $(KERN_DIR)/scalar.hpp kern/scalar.hpp

$(KERN_DIR)/compare: kern/compare.cpp kern/operations.inc $(KERN_DIR)/strict.o $(KERN_DIR)/scalar-test.o $(KERN_RUNTIME) $(GLASS_LIB)
	$(CXX) $(KERN_CXXFLAGS) $(KERN_WRAP) $(filter-out %.inc,$^) -ldl -lm -o $@

kern-test: $(KERN_DIR)/compare
	VETRO_GLASS_BACKEND=kern $<
	VETRO_GLASS_BACKEND=stream $<
	VETRO_GLASS_BACKEND=rust $<

BENCH_FLAGS := -O3 -ffp-contract=off -Wall -Wextra -Werror -Icrates/glass-ffi/include
$(KERN_DIR)/c.o: kern/bench/c.c | $(KERN_DIR)
	$(CC) $(BENCH_FLAGS) -std=c17 -c $< -o $@

$(KERN_DIR)/cpp.o: kern/bench/cpp.cpp | $(KERN_DIR)
	$(CXX) $(BENCH_FLAGS) -std=c++23 -c $< -o $@

$(KERN_DIR)/maps: kern/bench/maps.cpp $(filter $(KERN_DIR)/map-%,$(KERN_RUNTIME))
	$(CXX) $(BENCH_FLAGS) -std=c++23 $^ -lm -o $@

$(KERN_DIR)/bench: kern/bench/run.cpp $(KERN_DIR)/c.o $(KERN_DIR)/cpp.o $(KERN_MODEL) $(GLASS_LIB)
	$(CXX) $(BENCH_FLAGS) -std=c++23 $(KERN_WRAP) $^ -lm -ldl -o $@

.PHONY: kern-bench
kern-bench: $(KERN_DIR)/bench
	VETRO_GLASS_BACKEND=kern $<

# Rebuild all three comparison libraries for the same CPU features.
$(KERN_DIR)/equal-c.o: kern/bench/c.c crates/glass-ffi/include/glass_ffi.h | $(KERN_DIR)
	$(CC) $(BENCH_FLAGS) $(SCALAR_FLAGS) -std=c17 -c $< -o $@

$(KERN_DIR)/equal-cpp.o: kern/bench/cpp.cpp crates/glass-ffi/include/glass_ffi.h | $(KERN_DIR)
	$(CXX) $(BENCH_FLAGS) $(SCALAR_FLAGS) -std=c++23 -c $< -o $@

$(KERN_DIR)/rust/release/libglass_ffi.a: $(RUST_SOURCES) | $(KERN_DIR)
	RUSTFLAGS="-C target-feature=+avx2,+fma" $(CARGO) build -p glass-ffi --target-dir $(KERN_DIR)/rust --release --locked

$(KERN_DIR)/equal: kern/bench/run.cpp $(KERN_DIR)/equal-c.o $(KERN_DIR)/equal-cpp.o $(KERN_MODEL) $(KERN_DIR)/rust/release/libglass_ffi.a
	$(CXX) $(BENCH_FLAGS) -std=c++23 $(KERN_WRAP) $^ -lm -ldl -o $@

# Shaders are shipped as source for the GLES driver on every architecture.
.PHONY: fragment-rebuild fragment-verify
fragment-rebuild:
	python3 -B kern/shaders.py $(KERN_ROOT)/slop --write

fragment-verify:
	python3 -B kern/shaders.py $(KERN_ROOT)/slop

kern-verify: fragment-verify
