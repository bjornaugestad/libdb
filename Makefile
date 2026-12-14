# libdb: direct C compilation, one build tree per compiler and mode.
.DEFAULT_GOAL := all
.DELETE_ON_ERROR:

GCC ?= gcc
CLANG ?= clang
MODES := debug release asan ubsan lsan tsan san
COMPILERS := gcc clang
CONFIGS := $(foreach c,$(COMPILERS),$(addprefix $(c)_,$(MODES)))
PROFILE ?= mk/linux-x86_64-glibc.h
PROFILE_FROM ?= .build/gcc/debug/db_config.h
PYTHON ?= python3

# Keep clean separate from builds and installation.
ifneq ($(filter clean profile,$(MAKECMDGOALS)),)
ifneq ($(words $(MAKECMDGOALS)),1)
$(error Run clean/profile separately from other goals)
endif
endif

ifeq ($(BUILD),)

# Run configurations once, in sequence. Native submakes use the jobserver.
.NOTPARALLEL:
GOALS := $(or $(MAKECMDGOALS),all)
RUNS := $(addprefix run-,$(CONFIGS))
.PHONY: all check check-all install clean list profile $(RUNS) \
	$(COMPILERS) $(MODES) $(CONFIGS) \
	$(addprefix check-,$(COMPILERS) $(MODES) $(CONFIGS)) \
	$(addprefix install-,$(COMPILERS) $(MODES) $(CONFIGS))

all check check-all install: $(RUNS)
$(CONFIGS): %: run-%
$(addprefix check-,$(CONFIGS)): check-%: run-%
$(addprefix install-,$(CONFIGS)): install-%: run-%
$(foreach c,$(COMPILERS),$(eval $(c) check-$(c) install-$(c): \
	$(filter run-$(c)_%,$(RUNS))))
$(foreach m,$(MODES),$(eval $(m) check-$(m) install-$(m): \
	$(filter %_$(m),$(RUNS))))

family = $(word 1,$(subst _, ,$1))
mode = $(word 2,$(subst _, ,$1))
selectors = $1 $(call family,$1) $(call mode,$1)
build_goals = $(if $(filter all $(call selectors,$1),$(GOALS)),all)
test_goals = $(if $(filter check check-all $(addprefix check-,$(call selectors,$1)),$(GOALS)),check)
install_goals = $(if $(filter install $(addprefix install-,$(call selectors,$1)),$(GOALS)),install)

$(RUNS): run-%:
	@echo "=== $(call family,$*)/$(call mode,$*) ==="
	+$(MAKE) BUILD=$(call mode,$*) TOOLCHAIN=$(call family,$*) \
		$(call build_goals,$*) $(call test_goals,$*) \
		$(call install_goals,$*)

list:
	@printf '%s\n' $(CONFIGS)
# Capture the platform facts once from a completed reference configure.
# No probe or external build system runs during normal builds.
profile:
	@test -s "$(PROFILE_FROM)" || { \
		echo "Missing $(PROFILE_FROM); set PROFILE_FROM to an existing db_config.h" >&2; exit 1; }
	@test ! -e "$(PROFILE)" || { \
		echo "Profile already exists: $(PROFILE)" >&2; exit 1; }
	@mkdir -p "$(dir $(PROFILE))"
	@sed -E '/^#define[[:space:]]+(DEBUG|DIAGNOSTIC)([[:space:]]|$$)/d' \
		"$(PROFILE_FROM)" > "$(PROFILE).tmp"
	@grep -Eq '^#define[[:space:]]+SIZEOF_LONG[[:space:]]+8$$' "$(PROFILE).tmp"
	@grep -Eq '^#define[[:space:]]+HAVE_MUTEX_PTHREADS[[:space:]]+1$$' "$(PROFILE).tmp"
	@mv "$(PROFILE).tmp" "$(PROFILE)"
clean:
	rm -rf -- .build/gcc .build/clang

else

ifeq ($(filter $(TOOLCHAIN),$(COMPILERS)),)
$(error Unknown TOOLCHAIN=$(TOOLCHAIN))
endif
ifeq ($(filter $(BUILD),$(MODES)),)
$(error Unknown BUILD=$(BUILD))
endif
ifeq ($(wildcard $(PROFILE)),)
$(error Missing $(PROFILE); run make profile first)
endif

OUTDIR := .build/$(TOOLCHAIN)/$(BUILD)
VERSION := $(shell sed -n 's/^DB_CALVER="\([^"]*\)"$$/\1/p' dist/RELEASE)
BDB_ROOT ?= $(HOME)/opt/bdb/$(VERSION)
PREFIX := $(abspath $(BDB_ROOT)/$(TOOLCHAIN)/$(BUILD))
COMPILER := $(if $(filter gcc,$(TOOLCHAIN)),$(GCC),$(CLANG))
COMMON_CPPFLAGS := -I$(OUTDIR) -Isrc -Isrc/dbinc \
	-D_DEFAULT_SOURCE -D_GNU_SOURCE -D_REENTRANT
COMMON_CFLAGS := -std=gnu17 -pthread -Wall -Wextra
ifeq ($(BUILD),release)
MODE_CFLAGS := -O3 -DNDEBUG
else
MODE_CPPFLAGS := -DDEBUG=1 -DDIAGNOSTIC=1
ifeq ($(BUILD),debug)
MODE_CFLAGS := -O0 -g
else
SANITIZER_asan := address
SANITIZER_ubsan := undefined
SANITIZER_lsan := leak
SANITIZER_tsan := thread
SANITIZER_san := address,undefined,leak
MODE_LDFLAGS := -fsanitize=$(SANITIZER_$(BUILD))
MODE_CFLAGS := -Og -g $(MODE_LDFLAGS) -fno-omit-frame-pointer
endif
endif

COMPILE.c = $(COMPILER) $(COMMON_CPPFLAGS) $(MODE_CPPFLAGS) $(CPPFLAGS) \
	$(EXTRA_CPPFLAGS) $(COMMON_CFLAGS) $(MODE_CFLAGS) $(CFLAGS) $(EXTRA_CFLAGS)
LINK.c = $(COMPILER) $(COMMON_CFLAGS) $(MODE_CFLAGS) $(CFLAGS) \
	$(EXTRA_CFLAGS) $(MODE_LDFLAGS) $(LDFLAGS) $(EXTRA_LDFLAGS)
# Linux/glibc: preserve the optional io_uring choice in the profile.
SYSLIBS := -pthread -lm -ldl -lrt
ifneq ($(shell grep -E '^#define[[:space:]]+HAVE_IO_URING[[:space:]]+1' $(PROFILE)),)
SYSLIBS += -luring
endif

ASAN_OPTIONS ?= abort_on_error=1:detect_leaks=$(if $(filter asan,$(BUILD)),0,1)
UBSAN_OPTIONS ?= print_stacktrace=1:halt_on_error=1
TSAN_OPTIONS ?= halt_on_error=1
LSAN_OPTIONS ?= exitcode=23
export ASAN_OPTIONS UBSAN_OPTIONS TSAN_OPTIONS LSAN_OPTIONS
CHECK_TIMEOUT ?= 1800s

# Explicit C source list, taken from the LTS core-library build.
include mk/sources.mk
ifneq ($(shell grep -E '^#define[[:space:]]+HAVE_MUTEX_X86_64_GCC_ASSEMBLY[[:space:]]+1' $(PROFILE)),)
LIB_SRC += src/mutex/mut_tas.c
endif
TEST_SRC := $(addprefix test/c/cutest/,CuTest.c CuTests.c Runner.c) \
	$(addprefix test/c/suites/,TestChannel.c TestDbHotBackup.c \
	TestDbTuner.c TestEncryption.c TestEnvConfig.c TestEnvMethod.c \
	TestKeyExistErrorReturn.c TestPartial.c TestQueue.c)
objects = $(addprefix $(OUTDIR)/,$(1:.c=.o))
LIB_O := $(call objects,$(LIB_SRC))
TEST_O := $(call objects,$(TEST_SRC))
TUNER_O := $(call objects,util/db_tuner.c)
LIB := $(OUTDIR)/libdb.a
TEST := $(OUTDIR)/cutest
TUNER := $(OUTDIR)/db_tuner

# Preserve the configuration stamp when nothing has changed.
quote = '$(subst ','"'"',$(1))'
FLAGS := $(OUTDIR)/.native-flags
.PHONY: all check check-all install clean FORCE
FORCE:
$(FLAGS): FORCE
	@mkdir -p "$(@D)"
	@printf '%s\n' $(call quote,COMPILE=$(COMPILE.c)) \
		$(call quote,LINK=$(LINK.c)) $(call quote,AR=$(AR)) \
		$(call quote,SYSLIBS=$(SYSLIBS)) \
		$(call quote,PROFILE=$(PROFILE)) > "$@.tmp"
	@cmp -s "$@.tmp" "$@" && rm -f "$@.tmp" || mv -f "$@.tmp" "$@"

# Platform facts are explicit. Mode-specific DEBUG/DIAGNOSTIC are -D flags.
# Do not run configure, config.status, meson, ninja or libtool.
$(OUTDIR)/db_config.h: $(PROFILE) Makefile
	@mkdir -p "$(@D)"
	@{ printf '%s\n' '#if !defined(__linux__) || !defined(__x86_64__)' \
		'#error This profile requires Linux x86-64' '#endif'; \
		cat "$<"; } > "$@.tmp"
	@mv "$@.tmp" "$@"

# These are upstream's existing template substitutions, not probes.
GEN := dist/meson/gen_header.py
SUBS := dist/meson/db_subs.json
GEN_DEPS := $(GEN) $(SUBS) dist/RELEASE
PUBLIC_INPUTS := src/dbinc/db.in src/dbinc_auto/api_flags.in \
	src/dbinc_auto/ext_def.in src/dbinc_auto/ext_prot.in
$(OUTDIR)/db.h: $(PUBLIC_INPUTS) $(GEN_DEPS)
	@mkdir -p "$(@D)"
	$(PYTHON) $(GEN) "$@" $(SUBS) $(PUBLIC_INPUTS)
$(OUTDIR)/db_int.h: src/dbinc/db_int.in $(GEN_DEPS)
	@mkdir -p "$(@D)"
	$(PYTHON) $(GEN) "$@" $(SUBS) "$<"
$(OUTDIR)/db_int_def.h: src/dbinc_auto/int_def.in $(GEN_DEPS)
	@mkdir -p "$(@D)"
	$(PYTHON) $(GEN) "$@" $(SUBS) "$<"
$(OUTDIR)/clib_port.h: dist/clib_port.in $(GEN_DEPS)
	@mkdir -p "$(@D)"
	$(PYTHON) $(GEN) "$@" $(SUBS) "$<"
HEADERS := $(addprefix $(OUTDIR)/,db_config.h db.h db_int.h \
	db_int_def.h clib_port.h)

$(TEST_O): private TEST_CPPFLAGS = -Itest/c/cutest -Itest/c/suites -Itest/c/common
$(OUTDIR)/%.o: %.c Makefile mk/sources.mk $(FLAGS) | $(HEADERS)
	@mkdir -p "$(@D)"
	$(COMPILE.c) $(TEST_CPPFLAGS) -MMD -MP -MF "$@.d" -c "$<" -o "$@"

$(LIB): $(LIB_O) Makefile mk/sources.mk $(FLAGS)
	rm -f "$@"
	$(AR) rcs "$@" $(LIB_O)
$(TEST): $(TEST_O) $(LIB) $(FLAGS)
	$(LINK.c) -o "$@" $(TEST_O) $(LIB) $(SYSLIBS)
$(TUNER): $(TUNER_O) $(LIB) $(FLAGS)
	$(LINK.c) -o "$@" $(TUNER_O) $(LIB) $(SYSLIBS)

all: $(LIB) $(TEST) $(TUNER)
check check-all: all
	@set -e; cd "$(OUTDIR)"; \
		nm -u libdb.a > archive-symbols.txt; \
		case "$(BUILD)" in asan|san) grep -q __asan_ archive-symbols.txt ;; esac; \
		case "$(BUILD)" in ubsan|san) grep -q __ubsan_ archive-symbols.txt ;; esac; \
		case "$(BUILD)" in tsan) grep -q __tsan_ archive-symbols.txt ;; esac; \
		timeout --kill-after=5s "$(CHECK_TIMEOUT)" ./cutest

install: $(LIB)
	install -d "$(DESTDIR)$(PREFIX)/include" "$(DESTDIR)$(PREFIX)/lib"
	install -C -m 644 "$(OUTDIR)/db.h" "$(DESTDIR)$(PREFIX)/include/db.h"
	install -C -m 644 "$(LIB)" "$(DESTDIR)$(PREFIX)/lib/libdb.a"
	install -C -m 644 "$(FLAGS)" "$(DESTDIR)$(PREFIX)/build-flags.txt"

clean:
	rm -rf -- "$(OUTDIR)"

-include $(addsuffix .d,$(LIB_O) $(TEST_O) $(TUNER_O))
endif
