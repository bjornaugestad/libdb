#ifndef DB_LIMITS_H
#define DB_LIMITS_H

#include <stdint.h>

/* Storage and time units. */
#define	MEGABYTE	1048576
#define	GIGABYTE	1073741824

#define	NS_PER_MS	1000000		/* Nanoseconds in a millisecond */
#define	NS_PER_US	1000		/* Nanoseconds in a microsecond */
#define	NS_PER_SEC	1000000000	/* Nanoseconds in a second */
#define	US_PER_MS	1000		/* Microseconds in a millisecond */
#define	US_PER_SEC	1000000		/* Microseconds in a second */
#define	MS_PER_SEC	1000		/* Milliseconds in a second */

/* Basic page and record limits. */
#define	DB_MAX_PAGES	0xffffffff	/* >= # of pages in a file */
#define	DB_MAX_RECORDS	0xffffffff	/* >= # of records in a tree */
#define	RECNO_OOB	0		/* Illegal record number. */

/* Supported page sizes. */
#define	DB_MIN_PGSIZE	0x000200	/* Minimum page size (512). */
#define	DB_MAX_PGSIZE	0x010000	/* Maximum page size (65536). */

/* Minimum number of pages cached, by default. */
#define	DB_MINPAGECACHE	16

/*
 * If we are unable to determine the underlying filesystem block size, use
 * 8K on the grounds that most OS's use less than 8K for a VM page size.
 */
#define	DB_DEF_IOSIZE	(8 * 1024)

/* Fixed buffer and identifier sizes. */
/* This is the length of the buffer passed to DB_ENV->thread_id_string() */
#define	DB_THREADID_STRLEN	128
#define	DB_FILE_ID_LEN		20	/* Unique file ID length. */

// GID == Global Transaction ID
// We set the size of our global transaction id (gid) to be
// 128 in order to match that defined by the XA X/Open standard.
#define	DB_GID_SIZE	128
#define	DB_TXN_TOKEN_SIZE		20

/*
 * We use 1024 as the maximum path length.  It's too hard to figure out what
 * the real path length is, as it was traditionally stored in <sys/param.h>,
 * and that file isn't always available.
 */
#define	DB_MAXPATHLEN	1024

#define	PATH_DOT	"."	/* Current working directory. */

/* Cursor partitions and thread pin tracking. */
/*
 * Number of partitions the per-handle cursor free/active queues are sharded
 * into.  Must be a power of two so the partition index can be a mask of the
 * thread id.  A threaded (DB_THREAD) handle allocates this many extra
 * process-only mutexes; non-threaded handles allocate none (the queues are
 * accessed without locking, as before).
 */
#define	DB_CURSOR_NPART		8
#define	PINMAX 4

/* File identifiers and memory-pool page metadata. */
#define	DB_LOGFILEID_INVALID	-1
/*
 * File types for struct db access methods.  Negative numbers are reserved to struct db.
 */
#define	DB_FTYPE_SET		-1		/* Call pgin/pgout functions. */
#define	DB_FTYPE_NOTSET		 0		/* Don't call... */
#define	DB_LSN_OFF_NOTSET	-1		/* Not yet set. */
#define	DB_CLEARLEN_NOTSET	UINT32_MAX	/* Not yet set. */

/* Cryptography and integer compression. */
#define	DB_IV_BYTES     16		/* Bytes per IV */
#define	DB_MAC_KEY	20		/* Bytes per MAC checksum */
#define	CMP_INT_SPARE_VAL	0xFC	/* Smallest byte value that the integer
                       compression algorithm doesn't use */

/* DBT flags. */
#define	DB_DBT_APPMALLOC	0x001	/* Callback allocated memory. */
#define	DB_DBT_BULK		0x002	/* Internal: Insert if duplicate. */
#define	DB_DBT_DUPOK		0x004	/* Internal: Insert if duplicate. */
#define	DB_DBT_ISSET		0x008	/* Lower level calls set value. */
#define	DB_DBT_MALLOC		0x010	/* Return in malloc'd memory. */
#define	DB_DBT_MULTIPLE		0x020	/* References multiple records. */
#define	DB_DBT_PARTIAL		0x040	/* Partial put/get. */
#define	DB_DBT_REALLOC		0x080	/* Return in realloc'd memory. */
#define	DB_DBT_READONLY		0x100	/* Readonly, don't update. */
#define	DB_DBT_STREAMING	0x200	/* Internal: DBT is being streamed. */
#define	DB_DBT_USERCOPY		0x400	/* Use the user-supplied callback. */
#define	DB_DBT_USERMEM		0x800	/* Return in user's memory. */

#endif
