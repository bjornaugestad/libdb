#ifndef DB_DBT_H
#define DB_DBT_H

#include <stddef.h>
#include <stdint.h>
#include "dbinc/db_types.h"

/* Key/data structure -- a Data-Base Thang. */
struct db_dbt {
    void	 *data;			/* Key/data */
    uint32_t size;			/* key/data length */

    uint32_t ulen;			/* RO: length of user buffer. */
    uint32_t dlen;			/* RO: get/put record length. */
    uint32_t doff;			/* RO: get/put record offset. */

    void *app_data;

    uint32_t flags;
};


/* struct db_dbt flags. */
#define	DB_DBT_APPMALLOC	0x001	/* Callback allocated memory. */
#define	DB_DBT_BULK		0x002	/* Internal: Insert if duplicate. */
#define	DB_DBT_DUPOK		0x004	/* Internal: Insert if duplicate. */
#define	DB_DBT_ISSET		0x008	/* Lower level calls set value. */
#define	DB_DBT_MALLOC		0x010	/* Return in malloc'd memory. */
#define	DB_DBT_MULTIPLE		0x020	/* References multiple records. */
#define	DB_DBT_PARTIAL		0x040	/* Partial put/get. */
#define	DB_DBT_REALLOC		0x080	/* Return in realloc'd memory. */
#define	DB_DBT_READONLY		0x100	/* Readonly, don't update. */
#define	DB_DBT_STREAMING	0x200	/* Internal: struct db_dbt is being streamed. */
#define	DB_DBT_USERCOPY		0x400	/* Use the user-supplied callback. */
#define	DB_DBT_USERMEM		0x800	/* Return in user's memory. */

#if defined(__cplusplus)
extern "C" {
#endif

void dbt_set(struct db_dbt *dbt, const void *data, size_t size);
void dbt_init(struct db_dbt *dbt, const void *data, size_t size);
void dbt_free_if_needed(struct db_dbt *dbt);
void __dbt_userfree (struct db_dbt *, struct db_dbt *, struct db_dbt *);

/*
 * Functions for bulk operations.  These are available through the C API.
 * For C++, use DbMultiple*Iterator or DbMultiple*Builder.
 *
 * Bulk operations store multiple entries into a single struct db_dbt structure. The
 * following functions assist with creating and reading these Multiple DBTs.
 *
 * Initializers return the cursor. Pass its address to the other functions.
 * Readers clear the cursor and outputs at end of iteration. Reserve calls
 * return NULL destination(s) and preserve the cursor on insufficient space;
 * write calls clear the cursor on insufficient space.
 *
 * The basic layout for single data items is:
 *
 * -------------------------------------------------------------------------
 * | data1 | ... | dataN | ..... |-1 | dNLen | dNOff | ... | d1Len | d1Off |
 * -------------------------------------------------------------------------
 *
 * For the db_multiple_key_* functions, the items are in key/data pairs, so data1
 * would be a key, and data2 its corresponding value (N is always even).
 *
 * For the db_multiple_recno_* functions, the record number is stored along with
 * the len/off pair in the "header" section, and the list is zero terminated
 * (since -1 is a valid record number):
 *
 * --------------------------------------------------------------------------
 * | d1 |..| dN |..| 0 | dNLen | dNOff | recnoN |..| d1Len | d1Off | recno1 |
 * --------------------------------------------------------------------------
 */
void *db_multiple_init(const struct db_dbt *dbt);
void db_multiple_next(void **pointer, const struct db_dbt *dbt, void **data, uint32_t *len);
void db_multiple_key_next(void **pointer, const struct db_dbt *dbt, void **key,
    uint32_t *keylen, void **data, uint32_t *datalen);
void db_multiple_recno_next(void **pointer, const struct db_dbt *dbt, db_recno_t *recno,
    void **data, uint32_t *len);
void *db_multiple_write_init(struct db_dbt *dbt);
void *db_multiple_recno_write_init(struct db_dbt *dbt);
void db_multiple_reserve_next(void **pointer, struct db_dbt *dbt, void **data, size_t len);
void db_multiple_write_next(void **pointer, struct db_dbt *dbt, const void *data, size_t len);
void db_multiple_key_reserve_next(void **pointer, struct db_dbt *dbt, void **key,
    size_t keylen, void **data, size_t datalen);
void db_multiple_key_write_next(void **pointer, struct db_dbt *dbt, const void *key,
    size_t keylen, const void *data, size_t datalen);
void db_multiple_recno_reserve_next(void **pointer, struct db_dbt *dbt, db_recno_t recno,
    void **data, size_t len);
void db_multiple_recno_write_next(void **pointer, struct db_dbt *dbt, db_recno_t recno,
    const void *data, size_t len);

#if defined(__cplusplus)
}
#endif

#endif
