sed -ie '/#include[ ]*[<"]stdarg.h[>"]/d'  src/dbinc/debug.h

sed -ie '/#include[ ]*[<"]time.h[>"]/d'  src/db_int.h

sed -ie '/#include[ ]*[<"]db_config.h[>"]/d'  src/dbinc/log_verify.h test/c/common/test_util.h test/cbmc/stubs/db_config.h test/micro/source/bench.h

sed -ie '/#include[ ]*[<"]dbinc\/atomic.h[>"]/d'  src/dbinc/os.h

sed -ie '/#include[ ]*[<"]dbinc\/clock.h[>"]/d'  src/db_int.h

sed -ie '/#include[ ]*[<"]dbinc\/db_swap.h[>"]/d'  src/dbinc/log.h

sed -ie '/#include[ ]*[<"]dbinc\/globals.h[>"]/d'  src/db_int.h

sed -ie '/#include[ ]*[<"]dbinc\/queue.h[>"]/d'  src/db_int.h

sed -ie '/#include[ ]*[<"]dbinc_auto\/crypto_ext.h[>"]/d'  src/dbinc/crypto.h

sed -ie '/#include[ ]*[<"]dbinc_auto\/dbreg_ext.h[>"]/d'  src/dbinc/log.h

sed -ie '/#include[ ]*[<"]dbinc_auto\/fileops_auto.h[>"]/d'  src/dbinc/fop.h

sed -ie '/#include[ ]*[<"]dbinc_auto\/fileops_ext.h[>"]/d'  src/dbinc/fop.h

sed -ie '/#include[ ]*[<"]dbinc_auto\/heap_ext.h[>"]/d'  src/dbinc/heap.h

sed -ie '/#include[ ]*[<"]dbinc_auto\/hmac_ext.h[>"]/d'  src/dbinc/hmac.h

