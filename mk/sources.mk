# Core C source manifest from dist/meson.build (libdb LTS 2026.10.7.3).
# Linux/glibc, no language bindings, no optional DBM API.
# The conditional TAS source is selected in the top-level Makefile.
LIB_SRC := $(addprefix src/btree/, \
	bt_compact.c bt_compare.c bt_compress.c bt_conv.c bt_curadj.c \
	bt_cursor.c bt_delete.c bt_method.c bt_open.c bt_put.c bt_rec.c \
	bt_reclaim.c bt_recno.c bt_rsearch.c bt_search.c bt_split.c \
	bt_stat.c bt_upgrade.c bt_verify.c btree_auto.c btree_autop.c) \
	$(addprefix src/common/, \
	clock.c db_byteorder.c db_compint.c db_err.c db_getlong.c \
	db_idspace.c db_log2.c db_shash.c dbt.c mkpath.c openflags.c \
	os_method.c util_cache.c util_log.c util_sig.c zerofill.c) \
	$(addprefix src/crypto/,aes_method.c crypto.c \
	rijndael/rijndael-alg-fst.c rijndael/rijndael-api-fst.c \
	mersenne/mt19937db.c) \
	$(addprefix src/db/, \
	crdel_auto.c crdel_autop.c crdel_rec.c db_am.c db_auto.c \
	db_autop.c db_backup.c db_cam.c db_cds.c db_compact.c db_conv.c \
	db_copy.c db_dispatch.c db_dup.c db_iface.c db_join.c db_meta.c \
	db_method.c db_open.c db_overflow.c db_ovfl_vrfy.c db_pr.c \
	db_rec.c db_reclaim.c db_remove.c db_rename.c db_ret.c db_setid.c \
	db_setlsn.c db_sort_multiple.c db_stati.c db_truncate.c \
	db_upg_opd.c db_upg.c db_vrfy.c db_vrfyutil.c db.c partition.c) \
	$(addprefix src/dbreg/,dbreg_auto.c dbreg_autop.c dbreg_rec.c \
	dbreg_stat.c dbreg_util.c dbreg.c) \
	$(addprefix src/env/,env_alloc.c env_backup.c env_config.c \
	env_failchk.c env_file.c env_globals.c env_method.c env_name.c \
	env_open.c env_recover.c env_region.c env_register.c env_sig.c \
	env_stat.c) \
	$(addprefix src/fileops/,fileops_auto.c fileops_autop.c \
	fop_basic.c fop_rec.c fop_util.c) \
	$(addprefix src/hash/,hash_auto.c hash_autop.c hash_compact.c \
	hash_conv.c hash_dup.c hash_func.c hash_meta.c hash_method.c \
	hash_open.c hash_page.c hash_rec.c hash_reclaim.c hash_stat.c \
	hash_upgrade.c hash_verify.c hash.c) \
	$(addprefix src/heap/,heap_auto.c heap_autop.c heap_backup.c \
	heap_conv.c heap_method.c heap_open.c heap_rec.c heap_reclaim.c \
	heap_stat.c heap_verify.c heap.c) \
	$(addprefix src/hmac/,hmac.c sha1.c) \
	$(addprefix src/lock/,lock_deadlock.c lock_failchk.c lock_id.c \
	lock_list.c lock_method.c lock_region.c lock_stat.c lock_timer.c \
	lock_util.c lock.c) \
	$(addprefix src/log/,log_archive.c log_compare.c log_debug.c \
	log_get.c log_method.c log_print.c log_put.c log_stat.c \
	log_verify_auto.c log_verify_int.c log_verify_util.c log_verify.c \
	log.c) \
	$(addprefix src/mp/,mp_alloc.c mp_backup.c mp_bh.c mp_fget.c \
	mp_fmethod.c mp_fopen.c mp_fput.c mp_fset.c mp_method.c mp_mvcc.c \
	mp_region.c mp_register.c mp_resize.c mp_stat.c mp_sync.c \
	mp_trickle.c) \
	$(addprefix src/mutex/,mut_alloc.c mut_order.c mut_failchk.c \
	mut_method.c mut_pthread.c mut_region.c mut_stat.c) \
	$(addprefix src/os/,os_abort.c os_abs.c os_addrinfo.c os_aio.c \
	os_aio_iocp.c os_aio_kqueue.c os_aio_pool.c os_aio_posix.c \
	os_aio_uring.c os_alloc.c os_atomic.c os_clock.c os_config.c \
	os_csprng.c os_cpu.c os_ctime.c os_dir.c os_errno.c os_fid.c \
	os_flock.c os_fsync.c os_getenv.c os_handle.c os_map.c os_mkdir.c \
	os_open.c os_path.c os_pid.c os_rename.c os_root.c os_rpath.c \
	os_rw.c os_seek.c os_stack.c os_stat.c os_tmpdir.c os_truncate.c \
	os_uid.c os_unlink.c os_yield.c) \
	$(addprefix src/qam/,qam_auto.c qam_autop.c qam_conv.c \
	qam_files.c qam_method.c qam_open.c qam_rec.c qam_stat.c \
	qam_upgrade.c qam_verify.c qam.c) \
	$(addprefix src/rep/,rep_automsg.c rep_backup.c rep_elect.c \
	rep_lease.c rep_log.c rep_method.c rep_record.c rep_region.c \
	rep_stat.c rep_util.c rep_verify.c) \
	$(addprefix src/repmgr/,repmgr_auto.c repmgr_automsg.c \
	repmgr_autop.c repmgr_elect.c repmgr_method.c repmgr_msg.c \
	repmgr_net.c repmgr_posix.c repmgr_queue.c repmgr_rec.c \
	repmgr_sel.c repmgr_stat.c repmgr_util.c) \
	$(addprefix src/sequence/,seq_stat.c sequence.c) \
	$(addprefix src/txn/,txn_auto.c txn_autop.c txn_chkpt.c \
	txn_failchk.c txn_method.c txn_rec.c txn_recover.c txn_region.c \
	txn_stat.c txn_util.c txn.c) \
	$(addprefix src/xa/,xa_map.c xa.c) src/clib/snprintf.c
