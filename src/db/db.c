#include "db.h"
DB *dblist_next(const DB *elem)
{
    return elem->dblistlinks.tqe_next;
}

DB *dblist_first(const struct __dblist *head)
{
    return head->tqh_first;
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

