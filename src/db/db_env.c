#include <stdint.h>

#include "dbinc/db_env.h"
#include "dbinc/db_forwards.h"

uint32_t backup_isset_flags(const DB_BACKUP *backup, uint32_t mask)
{
    return backup->dbb_flags & mask;
}

void backup_set_flags(DB_BACKUP *backup, uint32_t mask)
{
    backup->dbb_flags |= mask;
}

void backup_clear_flags(DB_BACKUP *backup, uint32_t mask)
{
    backup->dbb_flags &= ~mask;
}

uint32_t env_get_flags(const ENV *env)
{
    return env->flags;
}

uint32_t env_isset_flags(const ENV *env, uint32_t mask)
{
    return env->flags & mask;
}

void env_set_flags(ENV *env, uint32_t mask)
{
    env->flags |= mask;
}

void env_clear_flags(ENV *env, uint32_t mask)
{
    env->flags &= ~mask;
}

void fdlist_init(struct __fdlist *head)
{
    head->tqh_first = NULL;
    head->tqh_last = &head->tqh_first;
}

DB_FH *fdlist_first(const struct __fdlist *head)
{
    return head->tqh_first;
}

void dblist_init(struct __dblist *head)
{
    head->tqh_first = NULL;
    head->tqh_last = &head->tqh_first;
}

