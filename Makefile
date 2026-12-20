# libdb: direct C compilation, one build tree per compiler and mode.
.DEFAULT_GOAL := all
.DELETE_ON_ERROR:

GCC ?= gcc
CLANG ?= clang
CCACHE ?= ccache
MODES := debug release asan ubsan lsan tsan san
COMPILERS := gcc clang
CONFIGS := $(foreach c,$(COMPILERS),$(addprefix $(c)_,$(MODES)))
# These headers are maintained directly, never generated.
CONFIG_HEADER := src/db_config.h
PUBLIC_HEADERS := src/db.h $(addprefix src/dbinc/, \
	db_btree_stat.h db_compact.h db_dbt.h db_distab.h db_env.h db_errno.h \
	db_forwards.h db_hash_stat.h db_heap_rid.h db_heap_stat.h db_key_range.h \
	db_limits.h db_lock.h db_lock_hstat.h db_lock_ilock.h db_lock_pstat.h \
	db_lock_stat.h db_lockreq.h db_log_cursor.h db_log_stat.h db_lsn.h \
	db_mpool_fstat.h db_mpool_stat.h db_mutex.h db_preplist.h db_queue_stat.h db_recops.h \
	db_rep_stat.h db_repmgr_conn_err.h db_repmgr_site.h db_repmgr_stat.h \
	db_seq_record.h db_sequence.h db_sequence_stat.h db_txn_active.h \
	db_txn_stat.h db_txn_token.h \
	db_typedefs.h db_types.h db_version.h shqueue.h)
HEADERS := $(CONFIG_HEADER) src/db_int.h $(PUBLIC_HEADERS)

# Public leaf headers and the extracted internal message buffer header.
# Umbrella and transitional headers are excluded until they are standalone.
STANDALONE_HEADERS := $(filter-out src/db.h \
	src/dbinc/db_distab.h src/dbinc/db_env.h src/dbinc/db_forwards.h \
	src/dbinc/db_mutex.h src/dbinc/db_recops.h src/dbinc/db_typedefs.h \
	src/dbinc/shqueue.h,$(PUBLIC_HEADERS)) src/dbinc/db_msgbuf.h

.PHONY: check-headers
check-headers:
	@set -e; for header in $(STANDALONE_HEADERS); do \
		echo "Checking $$header"; \
		printf '#include "%s"\ntypedef int libdb_header_check;\n' "$${header#src/}" | \
			$(GCC) -std=gnu17 -D_DEFAULT_SOURCE -D_GNU_SOURCE -Isrc \
			-Wall -Wextra -Wpedantic -Werror -x c -fsyntax-only -; \
		printf '#include "%s"\ntypedef int libdb_header_check;\n' "$${header#src/}" | \
			$(CLANG) -std=gnu17 -D_DEFAULT_SOURCE -D_GNU_SOURCE -Isrc \
			-Wall -Wextra -Wpedantic -Werror -x c -fsyntax-only -; \
	done

# Keep clean separate from builds and installation.
ifneq ($(filter clean,$(MAKECMDGOALS)),)
ifneq ($(words $(MAKECMDGOALS)),1)
$(error Run clean separately from other goals)
endif
endif

ifeq ($(BUILD),)

# Run configurations once, in sequence. Native submakes use the jobserver.
.NOTPARALLEL:
GOALS := $(or $(MAKECMDGOALS),all)
RUNS := $(addprefix run-,$(CONFIGS))
.PHONY: all check check-all install clean list $(RUNS) \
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

clean:
	rm -rf -- .build/gcc .build/clang

else

ifeq ($(filter $(TOOLCHAIN),$(COMPILERS)),)
$(error Unknown TOOLCHAIN=$(TOOLCHAIN))
endif
ifeq ($(filter $(BUILD),$(MODES)),)
$(error Unknown BUILD=$(BUILD))
endif
MISSING_HEADERS := $(filter-out $(wildcard $(HEADERS)),$(HEADERS))
ifneq ($(MISSING_HEADERS),)
$(error Missing $(MISSING_HEADERS); restore the checked-in headers)
endif

OUTDIR := .build/$(TOOLCHAIN)/$(BUILD)
VERSION := $(shell sed -n 's/^DB_CALVER="\([^"]*\)"$$/\1/p' RELEASE)
BDB_ROOT ?= $(HOME)/opt/bdb/$(VERSION)
PREFIX := $(abspath $(BDB_ROOT)/$(TOOLCHAIN)/$(BUILD))
COMPILER := $(if $(filter gcc,$(TOOLCHAIN)),$(GCC),$(CLANG))
COMMON_CPPFLAGS := -Isrc -Isrc/dbinc \
	-D_DEFAULT_SOURCE -D_GNU_SOURCE 
COMMON_CFLAGS := -std=gnu17 -pthread -Isrc \
	-Wall \
	-Wextra \
	-Wpedantic \
	-Wformat=2 \
	-Wformat-security \
	-Wstrict-prototypes \
	-Wmissing-prototypes \
	-Wold-style-definition \
	-Wshadow \
	-Wcast-qual \
	-Wcast-align \
	-Wcast-function-type \
	-Wundef \
	-Wvla \
	-Wredundant-decls \
	-Wunused \
	-Wunused-parameter \
	-Wunused-but-set-parameter
ifeq ($(BUILD),release)
MODE_CFLAGS := -O3 -DNDEBUG
else
MODE_CPPFLAGS := -DDEBUG=1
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

COMPILE.c = $(if $(filter gcc,$(TOOLCHAIN)),$(CCACHE)) $(COMPILER) $(COMMON_CPPFLAGS) $(MODE_CPPFLAGS) $(CPPFLAGS) \
	$(EXTRA_CPPFLAGS) $(COMMON_CFLAGS) $(MODE_CFLAGS) $(CFLAGS) $(EXTRA_CFLAGS)
LINK.c = $(COMPILER) $(COMMON_CFLAGS) $(MODE_CFLAGS) $(CFLAGS) \
	$(EXTRA_CFLAGS) $(MODE_LDFLAGS) $(LDFLAGS) $(EXTRA_LDFLAGS)
# Linux/glibc: preserve the optional io_uring choice in the profile.
SYSLIBS := -pthread -lm -ldl -lrt
ifneq ($(shell grep -E '^#define[[:space:]]+HAVE_IO_URING[[:space:]]+1' $(CONFIG_HEADER)),)
SYSLIBS += -luring
endif

ASAN_OPTIONS ?= abort_on_error=1:detect_leaks=$(if $(filter asan,$(BUILD)),0,1)
UBSAN_OPTIONS ?= print_stacktrace=1:halt_on_error=1
TSAN_OPTIONS ?= halt_on_error=1
LSAN_OPTIONS ?= exitcode=23
export ASAN_OPTIONS UBSAN_OPTIONS TSAN_OPTIONS LSAN_OPTIONS
CHECK_TIMEOUT ?= 1800s

# Explicit core-library objects (relative to OUTDIR).
OBJ = \
	src/btree/bt_compact.o \
	src/btree/bt_compare.o \
	src/btree/bt_compress.o \
	src/btree/bt_conv.o \
	src/btree/bt_curadj.o \
	src/btree/bt_cursor.o \
	src/btree/bt_delete.o \
	src/btree/bt_method.o \
	src/btree/bt_open.o \
	src/btree/bt_put.o \
	src/btree/bt_rec.o \
	src/btree/bt_reclaim.o \
	src/btree/bt_recno.o \
	src/btree/bt_rsearch.o \
	src/btree/bt_search.o \
	src/btree/bt_split.o \
	src/btree/bt_stat.o \
	src/btree/bt_upgrade.o \
	src/btree/bt_verify.o \
	src/btree/btree_auto.o \
	src/btree/btree_autop.o \
	src/common/clock.o \
	src/common/db_byteorder.o \
	src/common/db_compint.o \
	src/common/db_err.o \
	src/common/db_getlong.o \
	src/common/db_idspace.o \
	src/common/db_log2.o \
	src/common/db_shash.o \
	src/common/db_stat_print.o \
	src/common/dbt.o \
	src/common/mkpath.o \
	src/common/openflags.o \
	src/common/os_method.o \
	src/common/util_cache.o \
	src/common/util_log.o \
	src/common/util_sig.o \
	src/common/zerofill.o \
	src/crypto/aes_method.o \
	src/crypto/crypto.o \
	src/crypto/rijndael/rijndael-alg-fst.o \
	src/crypto/rijndael/rijndael-api-fst.o \
	src/crypto/mersenne/mt19937db.o \
	src/db/crdel_auto.o \
	src/db/crdel_autop.o \
	src/db/crdel_rec.o \
	src/db/db.o\
	src/db/db_am.o \
	src/db/db_auto.o \
	src/db/db_autop.o \
	src/db/db_backup.o \
	src/db/db_cam.o \
	src/db/db_cds.o \
	src/db/db_compact.o \
	src/db/db_conv.o \
	src/db/db_copy.o \
	src/db/db_dbt.o \
	src/db/db_dispatch.o \
	src/db/db_dup.o \
	src/db/db_env.o \
	src/db/db_iface.o \
	src/db/db_join.o \
	src/db/db_lsn.o \
	src/db/db_btree_stat.o \
	src/db/db_hash_stat.o \
	src/db/db_heap_rid.o \
	src/db/db_heap_stat.o \
	src/db/db_key_range.o \
	src/db/db_lock.o \
	src/db/db_lock_hstat.o \
	src/db/db_lock_ilock.o \
	src/db/db_lock_pstat.o \
	src/db/db_lock_stat.o \
	src/db/db_lockreq.o \
	src/db/db_log_stat.o \
	src/db/db_mpool_fstat.o \
	src/db/db_mpool_stat.o \
	src/db/db_preplist.o \
	src/db/db_queue_stat.o \
	src/db/db_rep_stat.o \
	src/db/db_repmgr_conn_err.o \
	src/db/db_repmgr_site.o \
	src/db/db_repmgr_stat.o \
	src/db/db_sequence_stat.o \
	src/db/db_txn_active.o \
	src/db/db_txn_stat.o \
	src/db/db_txn_token.o \
	src/db/db_meta.o \
	src/db/db_method.o \
	src/db/db_msgbuf.o \
	src/db/db_open.o \
	src/db/db_overflow.o \
	src/db/db_ovfl_vrfy.o \
	src/db/db_pr.o \
	src/db/db_rec.o \
	src/db/db_reclaim.o \
	src/db/db_remove.o \
	src/db/db_rename.o \
	src/db/db_ret.o \
	src/db/db_retok.o \
	src/db/db_setid.o \
	src/db/db_setlsn.o \
	src/db/db_sort_multiple.o \
	src/db/db_stati.o \
	src/db/db_truncate.o \
	src/db/db_upg_opd.o \
	src/db/db_upg.o \
	src/db/db_vrfy.o \
	src/db/db_vrfyutil.o \
	src/db/db.o \
	src/db/partition.o \
	src/dbreg/dbreg_auto.o \
	src/dbreg/dbreg_autop.o \
	src/dbreg/dbreg_rec.o \
	src/dbreg/dbreg_stat.o \
	src/dbreg/dbreg_util.o \
	src/dbreg/dbreg.o \
	src/env/env_alloc.o \
	src/env/env_backup.o \
	src/env/env_config.o \
	src/env/env_failchk.o \
	src/env/env_file.o \
	src/env/env_globals.o \
	src/env/env_method.o \
	src/env/env_name.o \
	src/env/env_open.o \
	src/env/env_recover.o \
	src/env/env_region.o \
	src/env/env_register.o \
	src/env/env_sig.o \
	src/env/env_stat.o \
	src/fileops/fileops_auto.o \
	src/fileops/fileops_autop.o \
	src/fileops/fop_basic.o \
	src/fileops/fop_rec.o \
	src/fileops/fop_util.o \
	src/hash/hash_auto.o \
	src/hash/hash_autop.o \
	src/hash/hash_compact.o \
	src/hash/hash_conv.o \
	src/hash/hash_dup.o \
	src/hash/hash_func.o \
	src/hash/hash_meta.o \
	src/hash/hash_method.o \
	src/hash/hash_open.o \
	src/hash/hash_page.o \
	src/hash/hash_rec.o \
	src/hash/hash_reclaim.o \
	src/hash/hash_stat.o \
	src/hash/hash_upgrade.o \
	src/hash/hash_verify.o \
	src/hash/hash.o \
	src/heap/heap_auto.o \
	src/heap/heap_autop.o \
	src/heap/heap_backup.o \
	src/heap/heap_conv.o \
	src/heap/heap_method.o \
	src/heap/heap_open.o \
	src/heap/heap_rec.o \
	src/heap/heap_reclaim.o \
	src/heap/heap_stat.o \
	src/heap/heap_verify.o \
	src/heap/heap.o \
	src/hmac/hmac.o \
	src/hmac/sha1.o \
	src/lock/lock_deadlock.o \
	src/lock/lock_failchk.o \
	src/lock/lock_id.o \
	src/lock/lock_list.o \
	src/lock/lock_method.o \
	src/lock/lock_region.o \
	src/lock/lock_stat.o \
	src/lock/lock_timer.o \
	src/lock/lock_util.o \
	src/lock/lock.o \
	src/log/log_archive.o \
	src/log/log_compare.o \
	src/log/log_debug.o \
	src/log/db_log_cursor.o \
	src/log/log_get.o \
	src/log/log_method.o \
	src/log/log_print.o \
	src/log/log_put.o \
	src/log/log_stat.o \
	src/log/log_verify_auto.o \
	src/log/log_verify_int.o \
	src/log/log_verify_util.o \
	src/log/log_verify.o \
	src/log/log.o \
	src/mp/mp_alloc.o \
	src/mp/mp_backup.o \
	src/mp/mp_bh.o \
	src/mp/mp_fget.o \
	src/mp/mp_fmethod.o \
	src/mp/mp_fopen.o \
	src/mp/mp_fput.o \
	src/mp/mp_fset.o \
	src/mp/mp_method.o \
	src/mp/mp_mvcc.o \
	src/mp/mp_region.o \
	src/mp/mp_register.o \
	src/mp/mp_resize.o \
	src/mp/mp_stat.o \
	src/mp/mp_sync.o \
	src/mp/mp_trickle.o \
	src/mutex/mut_alloc.o \
	src/mutex/mut_failchk.o \
	src/mutex/mut_method.o \
	src/mutex/mut_pthread.o \
	src/mutex/mut_region.o \
	src/mutex/mut_stat.o \
	src/os/os_aio.o \
	src/os/os_aio_kqueue.o \
	src/os/os_aio_pool.o \
	src/os/os_aio_posix.o \
	src/os/os_aio_uring.o \
	src/os/os_alloc.o \
	src/os/os_clock.o \
	src/os/os_config.o \
	src/os/os_csprng.o \
	src/os/os_cpu.o \
	src/os/os_ctime.o \
	src/os/os_dir.o \
	src/os/os_fid.o \
	src/os/os_flock.o \
	src/os/os_fsync.o \
	src/os/os_getenv.o \
	src/os/os_handle.o \
	src/os/os_map.o \
	src/os/os_mkdir.o \
	src/os/os_open.o \
	src/os/os_path.o \
	src/os/os_pid.o \
	src/os/os_rename.o \
	src/os/os_root.o \
	src/os/os_rpath.o \
	src/os/os_rw.o \
	src/os/os_seek.o \
	src/os/os_stat.o \
	src/os/os_tmpdir.o \
	src/os/os_truncate.o \
	src/os/os_uid.o \
	src/os/os_unlink.o \
	src/os/os_yield.o \
	src/qam/qam_auto.o \
	src/qam/qam_autop.o \
	src/qam/qam_conv.o \
	src/qam/qam_files.o \
	src/qam/qam_method.o \
	src/qam/qam_open.o \
	src/qam/qam_rec.o \
	src/qam/qam_stat.o \
	src/qam/qam_upgrade.o \
	src/qam/qam_verify.o \
	src/qam/qam.o \
	src/rep/rep_automsg.o \
	src/rep/rep_backup.o \
	src/rep/rep_elect.o \
	src/rep/rep_lease.o \
	src/rep/rep_log.o \
	src/rep/rep_method.o \
	src/rep/rep_record.o \
	src/rep/rep_region.o \
	src/rep/rep_stat.o \
	src/rep/rep_util.o \
	src/rep/rep_verify.o \
	src/repmgr/repmgr_auto.o \
	src/repmgr/repmgr_automsg.o \
	src/repmgr/repmgr_autop.o \
	src/repmgr/repmgr_elect.o \
	src/repmgr/repmgr_method.o \
	src/repmgr/repmgr_msg.o \
	src/repmgr/repmgr_net.o \
	src/repmgr/repmgr_posix.o \
	src/repmgr/repmgr_queue.o \
	src/repmgr/repmgr_rec.o \
	src/repmgr/repmgr_sel.o \
	src/repmgr/repmgr_stat.o \
	src/repmgr/repmgr_util.o \
	src/sequence/db_seq_record.o \
	src/sequence/db_sequence.o \
	src/sequence/seq_stat.o \
	src/txn/txn_auto.o \
	src/txn/txn_autop.o \
	src/txn/txn_chkpt.o \
	src/txn/txn_failchk.o \
	src/txn/txn_method.o \
	src/txn/txn_rec.o \
	src/txn/txn_recover.o \
	src/txn/txn_region.o \
	src/txn/txn_stat.o \
	src/txn/txn_util.o \
	src/txn/txn.o \
	src/xa/xa_map.o \
	src/xa/xa.o
ifneq ($(shell grep -E '^#define[[:space:]]+HAVE_MUTEX_X86_64_GCC_ASSEMBLY[[:space:]]+1' $(CONFIG_HEADER)),)
OBJ += src/mutex/mut_tas.o
endif
TEST_OBJ = \
	test/c/cutest/CuTest.o \
	test/c/cutest/CuTests.o \
	test/c/cutest/Runner.o \
	test/c/suites/TestChannel.o \
	test/c/suites/TestDbLsn.o \
	test/c/suites/TestDbSeqRecord.o \
	test/c/suites/TestDbSequence.o \
	test/c/suites/TestDbPreplist.o \
	test/c/suites/TestDbDbt.o \
	test/c/suites/TestDbHotBackup.o \
	test/c/suites/TestDbTuner.o \
	test/c/suites/TestEncryption.o \
	test/c/suites/TestEnvConfig.o \
	test/c/suites/TestEnvMethod.o \
	test/c/suites/TestKeyExistErrorReturn.o \
	test/c/suites/TestMpool.o \
	test/c/suites/TestPartial.o \
	test/c/suites/TestQueue.o
LIB_O := $(addprefix $(OUTDIR)/,$(OBJ))
TEST_O := $(addprefix $(OUTDIR)/,$(TEST_OBJ))
TUNER_O := $(OUTDIR)/util/db_tuner.o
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
		$(call quote,CONFIG_HEADER=$(CONFIG_HEADER)) > "$@.tmp"
	@cmp -s "$@.tmp" "$@" && rm -f "$@.tmp" || mv -f "$@.tmp" "$@"

$(TEST_O) $(addsuffix .json,$(TEST_O)): private TEST_CPPFLAGS = -Itest/c/cutest -Itest/c/suites -Itest/c/common
ifeq ($(TOOLCHAIN),clang)
CDB := $(OUTDIR)/compile_commands.json
CDB_FRAGMENTS := $(addsuffix .json,$(LIB_O) $(TEST_O) $(TUNER_O))

# Clang writes one compilation database fragment per object file.
$(OUTDIR)/%.o $(OUTDIR)/%.o.json &: %.c Makefile $(FLAGS) | $(HEADERS)
	@mkdir -p "$(@D)"
	$(COMPILE.c) $(TEST_CPPFLAGS) -MMD -MP -MF "$(OUTDIR)/$*.o.d" \
		-MT "$(OUTDIR)/$*.o" -MT "$(OUTDIR)/$*.o.json" \
		-MJ "$(OUTDIR)/$*.o.json" -c "$<" -o "$(OUTDIR)/$*.o"

$(CDB): $(CDB_FRAGMENTS)
	@set -e; { \
		printf '[\n'; \
		sed '$$s/,[[:space:]]*$$//' $(CDB_FRAGMENTS); \
		printf ']\n'; \
	} > "$@.tmp"; mv -f "$@.tmp" "$@"
else
$(OUTDIR)/%.o: %.c Makefile $(FLAGS) | $(HEADERS)
	@mkdir -p "$(@D)"
	$(COMPILE.c) $(TEST_CPPFLAGS) -MMD -MP -MF "$@.d" -c "$<" -o "$@"
endif

$(LIB): $(LIB_O) Makefile $(FLAGS)
	rm -f "$@"
	$(AR) rcs "$@" $(LIB_O)
$(TEST): $(TEST_O) $(LIB) $(FLAGS)
	$(LINK.c) -o "$@" $(TEST_O) $(LIB) $(SYSLIBS)
$(TUNER): $(TUNER_O) $(LIB) $(FLAGS)
	$(LINK.c) -o "$@" $(TUNER_O) $(LIB) $(SYSLIBS)

all: $(LIB) $(TEST) $(TUNER) $(CDB)
check check-all: all
	@set -e; cd "$(OUTDIR)"; \
		nm -u libdb.a > archive-symbols.txt; \
		case "$(BUILD)" in asan|san) grep -q __asan_ archive-symbols.txt ;; esac; \
		case "$(BUILD)" in ubsan|san) grep -q __ubsan_ archive-symbols.txt ;; esac; \
		case "$(BUILD)" in tsan) grep -q __tsan_ archive-symbols.txt ;; esac; \
		timeout --kill-after=5s "$(CHECK_TIMEOUT)" ./cutest

install: $(LIB)
	install -d "$(DESTDIR)$(PREFIX)/include/dbinc" "$(DESTDIR)$(PREFIX)/lib"
	install -C -m 644 "src/db.h" "$(DESTDIR)$(PREFIX)/include/db.h"
	install -C -m 644 $(filter src/dbinc/%,$(PUBLIC_HEADERS)) "$(DESTDIR)$(PREFIX)/include/dbinc/"
	install -C -m 644 "$(LIB)" "$(DESTDIR)$(PREFIX)/lib/libdb.a"
	install -C -m 644 "$(FLAGS)" "$(DESTDIR)$(PREFIX)/build-flags.txt"

clean:
	rm -rf -- "$(OUTDIR)"

-include $(addsuffix .d,$(LIB_O) $(TEST_O) $(TUNER_O))
endif
