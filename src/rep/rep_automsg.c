#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
/* Do not edit: automatically built by gen_msg.awk. */

#include "db_config.h"

#include "db_int.h"
#include "dbinc/db_page.h"
#include "dbinc/db_am.h"
#include "dbinc/mp.h"
#include "dbinc/txn.h"

int __rep_bulk_marshal(struct __env *env, __rep_bulk_args *argp, uint8_t *bp, size_t max, size_t *lenp)
{

    if (max < __REP_BULK_SIZE + (size_t)argp->bulkdata.size)
        return ENOMEM;
    uint8_t *start = bp;

    DB_HTONL_COPYOUT(env, bp, argp->len);
    DB_HTONL_COPYOUT(env, bp, argp->lsn.file);
    DB_HTONL_COPYOUT(env, bp, argp->lsn.offset);
    DB_HTONL_COPYOUT(env, bp, argp->bulkdata.size);
    if (argp->bulkdata.size > 0) {
        memcpy(bp, argp->bulkdata.data, argp->bulkdata.size);
        bp += argp->bulkdata.size;
    }

    *lenp = (size_t)(bp - start);
    return 0;
}

int __rep_bulk_unmarshal(struct __env *env, __rep_bulk_args *argp, uint8_t *bp, size_t max, uint8_t **nextp)
{

    size_t needed = __REP_BULK_SIZE;
    if (max < needed)
        goto too_few;
    DB_NTOHL_COPYIN(env, argp->len, bp);
    DB_NTOHL_COPYIN(env, argp->lsn.file, bp);
    DB_NTOHL_COPYIN(env, argp->lsn.offset, bp);
    DB_NTOHL_COPYIN(env, argp->bulkdata.size, bp);
    if (argp->bulkdata.size == 0)
        argp->bulkdata.data = NULL;
    else
        argp->bulkdata.data = bp;
    needed += (size_t)argp->bulkdata.size;
    if (max < needed)
        goto too_few;
    bp += argp->bulkdata.size;

    if (nextp != NULL)
        *nextp = bp;
    return 0;

too_few:
    __db_errx(env, DB_STR("5200", "Not enough input bytes to fill a __rep_bulk message"));
    return EINVAL;
}

int __rep_control_marshal(struct __env *env, __rep_control_args *argp, uint8_t *bp, size_t max, size_t *lenp)
{

    if (max < __REP_CONTROL_SIZE)
        return ENOMEM;
    uint8_t *start = bp;

    DB_HTONL_COPYOUT(env, bp, argp->rep_version);
    DB_HTONL_COPYOUT(env, bp, argp->log_version);
    DB_HTONL_COPYOUT(env, bp, argp->lsn.file);
    DB_HTONL_COPYOUT(env, bp, argp->lsn.offset);
    DB_HTONL_COPYOUT(env, bp, argp->rectype);
    DB_HTONL_COPYOUT(env, bp, argp->gen);
    DB_HTONL_COPYOUT(env, bp, argp->msg_sec);
    DB_HTONL_COPYOUT(env, bp, argp->msg_nsec);
    DB_HTONL_COPYOUT(env, bp, argp->flags);

    *lenp = (size_t)(bp - start);
    return 0;
}

int __rep_control_unmarshal(struct __env *env, __rep_control_args *argp, uint8_t *bp, size_t max,
    uint8_t **nextp)
{
    if (max < __REP_CONTROL_SIZE)
        goto too_few;
    DB_NTOHL_COPYIN(env, argp->rep_version, bp);
    DB_NTOHL_COPYIN(env, argp->log_version, bp);
    DB_NTOHL_COPYIN(env, argp->lsn.file, bp);
    DB_NTOHL_COPYIN(env, argp->lsn.offset, bp);
    DB_NTOHL_COPYIN(env, argp->rectype, bp);
    DB_NTOHL_COPYIN(env, argp->gen, bp);
    DB_NTOHL_COPYIN(env, argp->msg_sec, bp);
    DB_NTOHL_COPYIN(env, argp->msg_nsec, bp);
    DB_NTOHL_COPYIN(env, argp->flags, bp);

    if (nextp != NULL)
        *nextp = bp;
    return 0;

too_few:
    __db_errx(env, DB_STR("5201", "Not enough input bytes to fill a __rep_control message"));
    return EINVAL;
}

int __rep_egen_marshal(struct __env *env, __rep_egen_args *argp, uint8_t *bp, size_t max, size_t *lenp)
{

    if (max < __REP_EGEN_SIZE)
        return ENOMEM;
    uint8_t *start = bp;

    DB_HTONL_COPYOUT(env, bp, argp->egen);

    *lenp = (size_t)(bp - start);
    return 0;
}

int __rep_egen_unmarshal(struct __env *env, __rep_egen_args *argp, uint8_t *bp, size_t max, uint8_t **nextp)
{
    if (max < __REP_EGEN_SIZE)
        goto too_few;
    DB_NTOHL_COPYIN(env, argp->egen, bp);

    if (nextp != NULL)
        *nextp = bp;
    return 0;

too_few:
    __db_errx(env, DB_STR("5202", "Not enough input bytes to fill a __rep_egen message"));
    return EINVAL;
}

int __rep_fileinfo_marshal(struct __env *env, uint32_t version, __rep_fileinfo_args *argp, uint8_t *bp,
    size_t max, size_t *lenp)
{

    if (max < __REP_FILEINFO_SIZE + (size_t)argp->uid.size + (size_t)argp->info.size +
                  (size_t)argp->dir.size)
        return ENOMEM;
    uint8_t *start = bp;

    int copy_only = 0;
    if (version < DB_REPVERSION_47)
        copy_only = 1;
    if (copy_only) {
        memcpy(bp, &argp->pgsize, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->pgsize);
    if (copy_only) {
        memcpy(bp, &argp->pgno, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->pgno);
    if (copy_only) {
        memcpy(bp, &argp->max_pgno, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->max_pgno);
    if (copy_only) {
        memcpy(bp, &argp->filenum, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->filenum);
    if (copy_only) {
        memcpy(bp, &argp->finfo_flags, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->finfo_flags);
    if (copy_only) {
        memcpy(bp, &argp->type, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->type);
    if (copy_only) {
        memcpy(bp, &argp->db_flags, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->db_flags);
    if (copy_only) {
        memcpy(bp, &argp->uid.size, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->uid.size);
    if (argp->uid.size > 0) {
        memcpy(bp, argp->uid.data, argp->uid.size);
        bp += argp->uid.size;
    }
    if (copy_only) {
        memcpy(bp, &argp->info.size, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->info.size);
    if (argp->info.size > 0) {
        memcpy(bp, argp->info.data, argp->info.size);
        bp += argp->info.size;
    }
    if (copy_only) {
        memcpy(bp, &argp->dir.size, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->dir.size);
    if (argp->dir.size > 0) {
        memcpy(bp, argp->dir.data, argp->dir.size);
        bp += argp->dir.size;
    }

    *lenp = (size_t)(bp - start);
    return 0;
}

int __rep_fileinfo_unmarshal(struct __env *env, uint32_t version, __rep_fileinfo_args **argpp, uint8_t *bp,
    size_t max, uint8_t **nextp)
{
    __rep_fileinfo_args *argp;
    int ret;

    size_t needed = __REP_FILEINFO_SIZE;
    if (max < needed)
        goto too_few;
    ret = __os_malloc(env, sizeof(*argp), &argp);
    if (ret != 0)
        return ret;

    int copy_only = 0;
    if (version < DB_REPVERSION_47)
        copy_only = 1;
    if (copy_only) {
        memcpy(&argp->pgsize, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->pgsize, bp);
    if (copy_only) {
        memcpy(&argp->pgno, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->pgno, bp);
    if (copy_only) {
        memcpy(&argp->max_pgno, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->max_pgno, bp);
    if (copy_only) {
        memcpy(&argp->filenum, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->filenum, bp);
    if (copy_only) {
        memcpy(&argp->finfo_flags, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->finfo_flags, bp);
    if (copy_only) {
        memcpy(&argp->type, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->type, bp);
    if (copy_only) {
        memcpy(&argp->db_flags, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->db_flags, bp);
    if (copy_only) {
        memcpy(&argp->uid.size, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->uid.size, bp);
    if (argp->uid.size == 0)
        argp->uid.data = NULL;
    else
        argp->uid.data = bp;
    needed += (size_t)argp->uid.size;
    if (max < needed)
        goto too_few;
    bp += argp->uid.size;
    if (copy_only) {
        memcpy(&argp->info.size, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->info.size, bp);
    if (argp->info.size == 0)
        argp->info.data = NULL;
    else
        argp->info.data = bp;
    needed += (size_t)argp->info.size;
    if (max < needed)
        goto too_few;
    bp += argp->info.size;
    if (copy_only) {
        memcpy(&argp->dir.size, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->dir.size, bp);
    if (argp->dir.size == 0)
        argp->dir.data = NULL;
    else
        argp->dir.data = bp;
    needed += (size_t)argp->dir.size;
    if (max < needed)
        goto too_few;
    bp += argp->dir.size;

    if (nextp != NULL)
        *nextp = bp;
    *argpp = argp;
    return 0;

too_few:
    __db_errx(env, DB_STR("5203", "Not enough input bytes to fill a __rep_fileinfo message"));
    return EINVAL;
}

int __rep_fileinfo_v6_marshal(struct __env *env, uint32_t version, __rep_fileinfo_v6_args *argp, uint8_t *bp,
    size_t max, size_t *lenp)
{

    if (max < __REP_FILEINFO_V6_SIZE + (size_t)argp->uid.size + (size_t)argp->info.size)
        return ENOMEM;
    uint8_t *start = bp;

    int copy_only = 0;
    if (version < DB_REPVERSION_47)
        copy_only = 1;
    if (copy_only) {
        memcpy(bp, &argp->pgsize, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->pgsize);
    if (copy_only) {
        memcpy(bp, &argp->pgno, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->pgno);
    if (copy_only) {
        memcpy(bp, &argp->max_pgno, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->max_pgno);
    if (copy_only) {
        memcpy(bp, &argp->filenum, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->filenum);
    if (copy_only) {
        memcpy(bp, &argp->finfo_flags, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->finfo_flags);
    if (copy_only) {
        memcpy(bp, &argp->type, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->type);
    if (copy_only) {
        memcpy(bp, &argp->db_flags, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->db_flags);
    if (copy_only) {
        memcpy(bp, &argp->uid.size, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->uid.size);
    if (argp->uid.size > 0) {
        memcpy(bp, argp->uid.data, argp->uid.size);
        bp += argp->uid.size;
    }
    if (copy_only) {
        memcpy(bp, &argp->info.size, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->info.size);
    if (argp->info.size > 0) {
        memcpy(bp, argp->info.data, argp->info.size);
        bp += argp->info.size;
    }

    *lenp = (size_t)(bp - start);
    return 0;
}

int __rep_fileinfo_v6_unmarshal(struct __env *env, uint32_t version, __rep_fileinfo_v6_args **argpp,
    uint8_t *bp, size_t max, uint8_t **nextp)
{
    __rep_fileinfo_v6_args *argp;
    int ret;

    size_t needed = __REP_FILEINFO_V6_SIZE;
    if (max < needed)
        goto too_few;
    ret = __os_malloc(env, sizeof(*argp), &argp);
    if (ret != 0)
        return ret;

    int copy_only = 0;
    if (version < DB_REPVERSION_47)
        copy_only = 1;
    if (copy_only) {
        memcpy(&argp->pgsize, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->pgsize, bp);
    if (copy_only) {
        memcpy(&argp->pgno, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->pgno, bp);
    if (copy_only) {
        memcpy(&argp->max_pgno, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->max_pgno, bp);
    if (copy_only) {
        memcpy(&argp->filenum, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->filenum, bp);
    if (copy_only) {
        memcpy(&argp->finfo_flags, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->finfo_flags, bp);
    if (copy_only) {
        memcpy(&argp->type, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->type, bp);
    if (copy_only) {
        memcpy(&argp->db_flags, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->db_flags, bp);
    if (copy_only) {
        memcpy(&argp->uid.size, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->uid.size, bp);
    if (argp->uid.size == 0)
        argp->uid.data = NULL;
    else
        argp->uid.data = bp;
    needed += (size_t)argp->uid.size;
    if (max < needed)
        goto too_few;
    bp += argp->uid.size;
    if (copy_only) {
        memcpy(&argp->info.size, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->info.size, bp);
    if (argp->info.size == 0)
        argp->info.data = NULL;
    else
        argp->info.data = bp;
    needed += (size_t)argp->info.size;
    if (max < needed)
        goto too_few;
    bp += argp->info.size;

    if (nextp != NULL)
        *nextp = bp;
    *argpp = argp;
    return 0;

too_few:
    __db_errx(env, DB_STR("5204", "Not enough input bytes to fill a __rep_fileinfo_v6 message"));
    return EINVAL;
}

int __rep_grant_info_marshal(struct __env *env, __rep_grant_info_args *argp, uint8_t *bp, size_t max,
    size_t *lenp)
{

    if (max < __REP_GRANT_INFO_SIZE)
        return ENOMEM;
    uint8_t *start = bp;

    DB_HTONL_COPYOUT(env, bp, argp->msg_sec);
    DB_HTONL_COPYOUT(env, bp, argp->msg_nsec);

    *lenp = (size_t)(bp - start);
    return 0;
}

int __rep_grant_info_unmarshal(struct __env *env, __rep_grant_info_args *argp, uint8_t *bp, size_t max,
    uint8_t **nextp)
{
    if (max < __REP_GRANT_INFO_SIZE)
        goto too_few;
    DB_NTOHL_COPYIN(env, argp->msg_sec, bp);
    DB_NTOHL_COPYIN(env, argp->msg_nsec, bp);

    if (nextp != NULL)
        *nextp = bp;
    return 0;

too_few:
    __db_errx(env, DB_STR("5205", "Not enough input bytes to fill a __rep_grant_info message"));
    return EINVAL;
}

int __rep_logreq_marshal(struct __env *env, __rep_logreq_args *argp, uint8_t *bp, size_t max, size_t *lenp)
{

    if (max < __REP_LOGREQ_SIZE)
        return ENOMEM;
    uint8_t *start = bp;

    DB_HTONL_COPYOUT(env, bp, argp->endlsn.file);
    DB_HTONL_COPYOUT(env, bp, argp->endlsn.offset);

    *lenp = (size_t)(bp - start);
    return 0;
}

int __rep_logreq_unmarshal(struct __env *env, __rep_logreq_args *argp, uint8_t *bp, size_t max,
    uint8_t **nextp)
{
    if (max < __REP_LOGREQ_SIZE)
        goto too_few;
    DB_NTOHL_COPYIN(env, argp->endlsn.file, bp);
    DB_NTOHL_COPYIN(env, argp->endlsn.offset, bp);

    if (nextp != NULL)
        *nextp = bp;
    return 0;

too_few:
    __db_errx(env, DB_STR("5206", "Not enough input bytes to fill a __rep_logreq message"));
    return EINVAL;
}

int __rep_newfile_marshal(struct __env *env, __rep_newfile_args *argp, uint8_t *bp, size_t max, size_t *lenp)
{

    if (max < __REP_NEWFILE_SIZE)
        return ENOMEM;
    uint8_t *start = bp;

    DB_HTONL_COPYOUT(env, bp, argp->version);

    *lenp = (size_t)(bp - start);
    return 0;
}

int __rep_newfile_unmarshal(struct __env *env, __rep_newfile_args *argp, uint8_t *bp, size_t max,
    uint8_t **nextp)
{
    if (max < __REP_NEWFILE_SIZE)
        goto too_few;
    DB_NTOHL_COPYIN(env, argp->version, bp);

    if (nextp != NULL)
        *nextp = bp;
    return 0;

too_few:
    __db_errx(env, DB_STR("5207", "Not enough input bytes to fill a __rep_newfile message"));
    return EINVAL;
}

int __rep_update_marshal(struct __env *env, uint32_t version, __rep_update_args *argp, uint8_t *bp,
    size_t max, size_t *lenp)
{

    if (max < __REP_UPDATE_SIZE)
        return ENOMEM;
    uint8_t *start = bp;

    int copy_only = 0;
    if (version < DB_REPVERSION_47)
        copy_only = 1;
    if (copy_only) {
        memcpy(bp, &argp->first_lsn.file, sizeof(uint32_t));
        bp += sizeof(uint32_t);
        memcpy(bp, &argp->first_lsn.offset, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else {
        DB_HTONL_COPYOUT(env, bp, argp->first_lsn.file);
        DB_HTONL_COPYOUT(env, bp, argp->first_lsn.offset);
    }
    if (copy_only) {
        memcpy(bp, &argp->first_vers, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->first_vers);
    if (copy_only) {
        memcpy(bp, &argp->num_files, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_HTONL_COPYOUT(env, bp, argp->num_files);

    *lenp = (size_t)(bp - start);
    return 0;
}

int __rep_update_unmarshal(struct __env *env, uint32_t version, __rep_update_args **argpp, uint8_t *bp,
    size_t max, uint8_t **nextp)
{
    __rep_update_args *argp;
    int ret;

    if (max < __REP_UPDATE_SIZE)
        goto too_few;
    ret = __os_malloc(env, sizeof(*argp), &argp);
    if (ret != 0)
        return ret;

    int copy_only = 0;
    if (version < DB_REPVERSION_47)
        copy_only = 1;
    if (copy_only) {
        memcpy(&argp->first_lsn.file, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
        memcpy(&argp->first_lsn.offset, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else {
        DB_NTOHL_COPYIN(env, argp->first_lsn.file, bp);
        DB_NTOHL_COPYIN(env, argp->first_lsn.offset, bp);
    }
    if (copy_only) {
        memcpy(&argp->first_vers, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->first_vers, bp);
    if (copy_only) {
        memcpy(&argp->num_files, bp, sizeof(uint32_t));
        bp += sizeof(uint32_t);
    } else
        DB_NTOHL_COPYIN(env, argp->num_files, bp);

    if (nextp != NULL)
        *nextp = bp;
    *argpp = argp;
    return 0;

too_few:
    __db_errx(env, DB_STR("5208", "Not enough input bytes to fill a __rep_update message"));
    return EINVAL;
}

int __rep_vote_info_marshal(struct __env *env, __rep_vote_info_args *argp, uint8_t *bp, size_t max,
    size_t *lenp)
{

    if (max < __REP_VOTE_INFO_SIZE)
        return ENOMEM;
    uint8_t *start = bp;

    DB_HTONL_COPYOUT(env, bp, argp->egen);
    DB_HTONL_COPYOUT(env, bp, argp->nsites);
    DB_HTONL_COPYOUT(env, bp, argp->nvotes);
    DB_HTONL_COPYOUT(env, bp, argp->priority);
    DB_HTONL_COPYOUT(env, bp, argp->spare_pri);
    DB_HTONL_COPYOUT(env, bp, argp->tiebreaker);
    DB_HTONL_COPYOUT(env, bp, argp->data_gen);

    *lenp = (size_t)(bp - start);
    return 0;
}

int __rep_vote_info_unmarshal(struct __env *env, __rep_vote_info_args *argp, uint8_t *bp, size_t max,
    uint8_t **nextp)
{
    if (max < __REP_VOTE_INFO_SIZE)
        goto too_few;
    DB_NTOHL_COPYIN(env, argp->egen, bp);
    DB_NTOHL_COPYIN(env, argp->nsites, bp);
    DB_NTOHL_COPYIN(env, argp->nvotes, bp);
    DB_NTOHL_COPYIN(env, argp->priority, bp);
    DB_NTOHL_COPYIN(env, argp->spare_pri, bp);
    DB_NTOHL_COPYIN(env, argp->tiebreaker, bp);
    DB_NTOHL_COPYIN(env, argp->data_gen, bp);

    if (nextp != NULL)
        *nextp = bp;
    return 0;

too_few:
    __db_errx(env, DB_STR("5209", "Not enough input bytes to fill a __rep_vote_info message"));
    return EINVAL;
}

int __rep_vote_info_v5_marshal(struct __env *env, __rep_vote_info_v5_args *argp, uint8_t *bp, size_t max,
    size_t *lenp)
{

    if (max < __REP_VOTE_INFO_V5_SIZE)
        return ENOMEM;
    uint8_t *start = bp;

    DB_HTONL_COPYOUT(env, bp, argp->egen);
    DB_HTONL_COPYOUT(env, bp, argp->nsites);
    DB_HTONL_COPYOUT(env, bp, argp->nvotes);
    DB_HTONL_COPYOUT(env, bp, argp->priority);
    DB_HTONL_COPYOUT(env, bp, argp->tiebreaker);

    *lenp = (size_t)(bp - start);
    return 0;
}

int __rep_vote_info_v5_unmarshal(struct __env *env, __rep_vote_info_v5_args *argp, uint8_t *bp, size_t max,
    uint8_t **nextp)
{
    if (max < __REP_VOTE_INFO_V5_SIZE)
        goto too_few;
    DB_NTOHL_COPYIN(env, argp->egen, bp);
    DB_NTOHL_COPYIN(env, argp->nsites, bp);
    DB_NTOHL_COPYIN(env, argp->nvotes, bp);
    DB_NTOHL_COPYIN(env, argp->priority, bp);
    DB_NTOHL_COPYIN(env, argp->tiebreaker, bp);

    if (nextp != NULL)
        *nextp = bp;
    return 0;

too_few:
    __db_errx(env, DB_STR("5210", "Not enough input bytes to fill a __rep_vote_info_v5 message"));
    return EINVAL;
}

void __rep_lsn_hist_key_marshal(struct __env *env, __rep_lsn_hist_key_args *argp, uint8_t *bp)
{
    DB_HTONL_COPYOUT(env, bp, argp->version);
    DB_HTONL_COPYOUT(env, bp, argp->gen);
}

int __rep_lsn_hist_key_unmarshal(struct __env *env, __rep_lsn_hist_key_args *argp, uint8_t *bp, size_t max,
    uint8_t **nextp)
{
    if (max < __REP_LSN_HIST_KEY_SIZE)
        goto too_few;
    DB_NTOHL_COPYIN(env, argp->version, bp);
    DB_NTOHL_COPYIN(env, argp->gen, bp);

    if (nextp != NULL)
        *nextp = bp;
    return 0;

too_few:
    __db_errx(env, DB_STR("5211", "Not enough input bytes to fill a __rep_lsn_hist_key message"));
    return EINVAL;
}

void __rep_lsn_hist_data_marshal(struct __env *env, __rep_lsn_hist_data_args *argp, uint8_t *bp)
{
    DB_HTONL_COPYOUT(env, bp, argp->envid);
    DB_HTONL_COPYOUT(env, bp, argp->lsn.file);
    DB_HTONL_COPYOUT(env, bp, argp->lsn.offset);
    DB_HTONL_COPYOUT(env, bp, argp->hist_sec);
    DB_HTONL_COPYOUT(env, bp, argp->hist_nsec);
}

int __rep_lsn_hist_data_unmarshal(struct __env *env, __rep_lsn_hist_data_args *argp, uint8_t *bp, size_t max,
    uint8_t **nextp)
{
    if (max < __REP_LSN_HIST_DATA_SIZE)
        goto too_few;
    DB_NTOHL_COPYIN(env, argp->envid, bp);
    DB_NTOHL_COPYIN(env, argp->lsn.file, bp);
    DB_NTOHL_COPYIN(env, argp->lsn.offset, bp);
    DB_NTOHL_COPYIN(env, argp->hist_sec, bp);
    DB_NTOHL_COPYIN(env, argp->hist_nsec, bp);

    if (nextp != NULL)
        *nextp = bp;
    return 0;

too_few:
    __db_errx(env, DB_STR("5212", "Not enough input bytes to fill a __rep_lsn_hist_data message"));
    return EINVAL;
}
