<<<<<<< HEAD
#include "dbinc/db_env.h"
=======
#include <stdint.h>

#include "dbinc/db_env.h"
#include "dbinc/db_forwards.h"
>>>>>>> 8f2cd4d89 (Slashing the monster)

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

DB *dblist_first(const struct __dblist *head)
{
    return head->tqh_first;
}

DB *dblist_next(const DB *elem)
{
    return elem->dblistlinks.tqe_next;
}

void dblist_insert_head(struct __dblist *head, DB *elem)
{
    elem->dblistlinks.tqe_next = head->tqh_first;
    if (elem->dblistlinks.tqe_next != NULL)
        head->tqh_first->dblistlinks.tqe_prev = &elem->dblistlinks.tqe_next;
    else
        head->tqh_last = &elem->dblistlinks.tqe_next;
    head->tqh_first = elem;
    elem->dblistlinks.tqe_prev = &head->tqh_first;
}

void dblist_insert_after(struct __dblist *head, DB *after,
    DB *elem)
{
    elem->dblistlinks.tqe_next = after->dblistlinks.tqe_next;
    if (elem->dblistlinks.tqe_next != NULL)
        elem->dblistlinks.tqe_next->dblistlinks.tqe_prev = &elem->dblistlinks.tqe_next;
    else
        head->tqh_last = &elem->dblistlinks.tqe_next;
    after->dblistlinks.tqe_next = elem;
    elem->dblistlinks.tqe_prev = &after->dblistlinks.tqe_next;
}

void dblist_remove(struct __dblist *head, DB *elem)
{
    if (elem->dblistlinks.tqe_next != NULL)
        elem->dblistlinks.tqe_next->dblistlinks.tqe_prev = elem->dblistlinks.tqe_prev;
    else
        head->tqh_last = elem->dblistlinks.tqe_prev;
    *elem->dblistlinks.tqe_prev = elem->dblistlinks.tqe_next;
}
