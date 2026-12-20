#include <stdbool.h>
#include <stdint.h>

#include "db.h"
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

uint32_t env_get_flags(const struct __env *env)
{
    return env->flags;
}

uint32_t env_isset_flags(const struct __env *env, uint32_t mask)
{
    return env->flags & mask;
}

void env_set_flags(struct __env *env, uint32_t mask)
{
    env->flags |= mask;
}

void env_clear_flags(struct __env *env, uint32_t mask)
{
    env->flags &= ~mask;
}

bool env_open_called(const struct __env *env)
{
    return env_isset_flags(env, ENV_OPEN_CALLED) != 0;
}

bool env_alive_on(const struct __env *env)
{
    return env->env_dbenv->is_alive != NULL;
}

uint32_t env_cdb_locking(const struct __env *env)
{
    return env_isset_flags(env, ENV_CDB);
}

bool env_crypto_on(const struct __env *env)
{
    return env->env_crypto_handle != NULL;
}

bool env_locking_on(const struct __env *env)
{
    return env->env_lk_handle != NULL;
}

bool env_logging_on(const struct __env *env)
{
    return env->env_lg_handle != NULL;
}

bool env_mpool_on(const struct __env *env)
{
    return env->env_mp_handle != NULL;
}

bool env_mutex_on(const struct __env *env)
{
    return env->env_mutex_handle != NULL;
}

bool env_txn_on(const struct __env *env)
{
    return env->env_tx_handle != NULL;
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


