# KSM1 machine 62 uses the baseline Linux x86-64 ISA (including SSE2).
# Probe the compilation target, so cross builds never use the build host's CPU.
KERN_TARGET := $(shell $(CXX) -dumpmachine)
KERN_OPS := $(shell sed -n 's/^ENTRY(\([a-z_]*\))/glass_\1/p' $(ENGINE)/kern/operations.inc)
KERN_WRAP := $(foreach op,$(KERN_OPS),-Wl,--wrap=$(op))
MODEL_BACKEND := rust
ifneq ($(findstring linux,$(KERN_TARGET)),)
ifneq ($(filter x86_64-%,$(KERN_TARGET)),)
ifeq ($(findstring x32,$(KERN_TARGET)),)
ifneq ($(VETRO_GLASS_BACKEND),rust)
MODEL_BACKEND := kern
MODEL_FLAGS := $(KERN_WRAP)
endif
endif
endif
endif
