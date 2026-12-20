#include "dbinc/db_lsn.h"
#include <inttypes.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "db_config.h"
#include "db_int.h"
#include "dbinc/db_stat_print.h"

void stat_print_hex(const struct __env *env, const char *msg, unsigned long value)
{
    __db_msg(env, "%#lx\t%s", value, msg);
}

void stat_print_int64(const struct __env *env, const char *msg, int64_t value)
{
    __db_msg(env, "%" PRId64 "\t%s", value, msg);
}

void stat_print_isset(const struct __env *env, const char *msg, bool is_set)
{
    __db_msg(env, "%sSet\t%s", is_set ? " " : "!", msg);
}

void stat_print_long(const struct __env *env, const char *msg, long value)
{
    __db_msg(env, "%ld\t%s", value, msg);
}

void stat_print_lsn(const struct __env *env, const char *msg, const struct db_lsn *lsn)
{
    __db_msg(env, "%lu/%lu\t%s", (unsigned long)lsn->file, (unsigned long)lsn->offset, msg);
}

void stat_print_octal(const struct __env *env, const char *msg, unsigned long value)
{
    __db_msg(env, "%#lo\t%s", value, msg);
}

void stat_print_pointer(const struct __env *env, const char *msg, const void *p)
{
    __db_msg(env, "%#lx\t%s", (unsigned long)(uintptr_t)p, msg);
}

void stat_print_string(const struct __env *env, const char *msg, const char *value)
{
    __db_msg(env, "%s\t%s", value == NULL ? "!Set" : value, msg);
}

void stat_print_ulong(const struct __env *env, const char *msg, unsigned long value)
{
    __db_msg(env, "%lu\t%s", value, msg);
}
