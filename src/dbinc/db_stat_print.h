#include "dbinc/db_lsn.h"
#ifndef DB_STAT_PRINT_H
#define DB_STAT_PRINT_H

#include <stdbool.h>
#include <stdint.h>
#include "dbinc/db_forwards.h"

void stat_print_hex(const struct __env *env, const char *msg, unsigned long value);
void stat_print_int64(const struct __env *env, const char *msg, int64_t value);
void stat_print_isset(const struct __env *env, const char *msg, bool is_set);
void stat_print_long(const struct __env *env, const char *msg, long value);
void stat_print_lsn(const struct __env *env, const char *msg, const struct db_lsn *lsn);
void stat_print_octal(const struct __env *env, const char *msg, unsigned long value);
void stat_print_pointer(const struct __env *env, const char *msg, const void *p);
void stat_print_string(const struct __env *env, const char *msg, const char *value);
void stat_print_ulong(const struct __env *env, const char *msg, unsigned long value);

#endif
