#include "dbinc/db_lsn.h"
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#ifndef _DB_PAGE_H_
#define _DB_PAGE_H_

#if defined(__cplusplus)
extern "C" {
#endif

/*
 * struct db page formats.
 *
 * !!!
 * This implementation requires that values within the following structures
 * NOT be padded -- note, ANSI C permits random padding within structures.
 * If your compiler pads randomly you can just forget ever making struct db run on
 * your system.  In addition, no data type can require larger alignment than
 * its own size, e.g., a 4-byte data element may not require 8-byte alignment.
 *
 * Note that key/data lengths are often stored in db_indx_t's -- this is
 * not accidental, nor does it limit the key/data size.  If the key/data
 * item fits on a page, it's guaranteed to be small enough to fit into a
 * db_indx_t, and storing it in one saves space.
 */

#define PGNO_INVALID 0 /* Invalid page number in any database. */
#define PGNO_BASE_MD 0 /* Base database: metadata page number. */

/* Page types. */
#define P_INVALID 0       /* Invalid page type. */
#define __P_DUPLICATE 1   /* Duplicate. DEPRECATED in 3.1 */
#define P_HASH_UNSORTED 2 /* Hash pages created pre 4.6. DEPRECATED */
#define P_IBTREE 3        /* Btree internal. */
#define P_IRECNO 4        /* Recno internal. */
#define P_LBTREE 5        /* Btree leaf. */
#define P_LRECNO 6        /* Recno leaf. */
#define P_OVERFLOW 7      /* Overflow. */
#define P_HASHMETA 8      /* Hash metadata page. */
#define P_BTREEMETA 9     /* Btree metadata page. */
#define P_QAMMETA 10      /* Queue metadata page. */
#define P_QAMDATA 11      /* Queue data page. */
#define P_LDUP 12         /* Off-page duplicate leaf. */
#define P_HASH 13         /* Sorted hash page. */
#define P_HEAPMETA 14     /* Heap metadata page. */
#define P_HEAP 15         /* Heap data page. */
#define P_IHEAP 16        /* Heap internal. */
#define P_PAGETYPE_MAX 17
/* Flag to __db_new */
#define P_DONTEXTEND 0x8000 /* Don't allocate if there are no free pages. */

/*
 * When we create pages in mpool, we ask mpool to clear some number of bytes
 * in the header.  This number must be at least as big as the regular page
 * headers and cover enough of the btree and hash meta-data pages to obliterate
 * the page type.
 */
#define DB_PAGE_DB_LEN 32
#define DB_PAGE_QUEUE_LEN 0

/************************************************************************
 GENERIC METADATA PAGE HEADER
 *
 * !!!
 * The magic and version numbers have to be in the same place in all versions
 * of the metadata page as the application may not have upgraded the database.
 ************************************************************************/
typedef struct _dbmeta33 {
    struct db_lsn lsn;           /* 00-07: LSN. */
    db_pgno_t pgno;       /* 08-11: Current page number. */
    uint32_t magic;       /* 12-15: Magic number. */
    uint32_t version;     /* 16-19: Version. */
    uint32_t pagesize;    /* 20-23: Pagesize. */
    uint8_t encrypt_alg; /*    24: Encryption algorithm. */
    uint8_t type;        /*    25: Page type. */
#define DBMETA_CHKSUM 0x01
#define DBMETA_PART_RANGE 0x02
#define DBMETA_PART_CALLBACK 0x04
    uint8_t metaflags;    /* 26: Meta-only flags */
    uint8_t unused1;      /* 27: Unused. */
    uint32_t free;         /* 28-31: Free list page number. */
    db_pgno_t last_pgno;   /* 32-35: Page number of last page in db. */
    uint32_t nparts;       /* 36-39: Number of partitions. */
    uint32_t key_count;    /* 40-43: Cached key count. */
    uint32_t record_count; /* 44-47: Cached record count. */
    uint32_t flags;        /* 48-51: Flags: unique to each AM. */
                           /* 52-71: Unique file ID. */
    uint8_t uid[DB_FILE_ID_LEN];
} DBMETA33, DBMETA;

static inline db_pgno_t dbmeta_get_pgno(const DBMETA *meta)
{
    return meta->pgno;
}

static inline uint8_t dbmeta_get_type(const DBMETA *meta)
{
    return meta->type;
}

static inline struct db_lsn dbmeta_get_lsn(const DBMETA *meta)
{
    return meta->lsn;
}

static inline struct db_lsn dbmeta_set_lsn(DBMETA *meta, struct db_lsn value)
{
    return meta->lsn = value;
}

static inline struct db_lsn *dbmeta_lsn_ref(DBMETA *meta)
{
    return &meta->lsn;
}

/************************************************************************
 BTREE METADATA PAGE LAYOUT
 ************************************************************************/
typedef struct _btmeta33 {
#define BTM_DUP 0x001      /*	  Duplicates. */
#define BTM_RECNO 0x002    /*	  Recno tree. */
#define BTM_RECNUM 0x004   /*	  Btree: maintain record count. */
#define BTM_FIXEDLEN 0x008 /*	  Recno: fixed length records. */
#define BTM_RENUMBER 0x010 /*	  Recno: renumber on insert/delete. */
#define BTM_SUBDB 0x020    /*	  Subdatabases. */
#define BTM_DUPSORT 0x040  /*	  Duplicates are sorted. */
#define BTM_COMPRESS 0x080 /*	  Compressed. */
#define BTM_MASK 0x0ff
    DBMETA dbmeta; /* 00-71: Generic meta-data header. */

    uint32_t unused1;            /* 72-75: Unused space. */
    uint32_t minkey;             /* 76-79: Btree: Minkey. */
    uint32_t re_len;             /* 80-83: Recno: fixed-length record length. */
    uint32_t re_pad;             /* 84-87: Recno: fixed-length record pad. */
    uint32_t root;               /* 88-91: Root page. */
    uint32_t unused2[92];        /* 92-459: Unused space. */
    uint32_t crypto_magic;       /* 460-463: Crypto magic number */
    uint32_t trash[3];           /* 464-475: Trash space - Do not use */
    uint8_t iv[DB_IV_BYTES];    /* 476-495: Crypto IV */
    uint8_t chksum[DB_MAC_KEY]; /* 496-511: Page chksum */

    /*
     * Minimum page size is 512.
     */
} BTMETA33, BTMETA;

/************************************************************************
 HASH METADATA PAGE LAYOUT
 ************************************************************************/
typedef struct _hashmeta33 {
#define DB_HASH_DUP 0x01     /*	  Duplicates. */
#define DB_HASH_SUBDB 0x02   /*	  Subdatabases. */
#define DB_HASH_DUPSORT 0x04 /*	  Duplicates are sorted. */
    DBMETA dbmeta;           /* 00-71: Generic meta-data page header. */

    uint32_t max_bucket; /* 72-75: ID of Maximum bucket in use */
    uint32_t high_mask;  /* 76-79: Modulo mask into table */
    uint32_t low_mask;   /* 80-83: Modulo mask into table lower half */
    uint32_t ffactor;    /* 84-87: Fill factor */
    uint32_t nelem;      /* 88-91: Number of keys in hash table */
    uint32_t h_charkey;  /* 92-95: Value of hash(CHARKEY) */
#define NCACHED 32       /* number of spare points */
                         /* 96-223: Spare pages for overflow */
    uint32_t spares[NCACHED];
    uint32_t unused[59];         /* 224-459: Unused space */
    uint32_t crypto_magic;       /* 460-463: Crypto magic number */
    uint32_t trash[3];           /* 464-475: Trash space - Do not use */
    uint8_t iv[DB_IV_BYTES];    /* 476-495: Crypto IV */
    uint8_t chksum[DB_MAC_KEY]; /* 496-511: Page chksum */

    /*
     * Minimum page size is 512.
     */
} HMETA33, HMETA;

/************************************************************************
 HEAP METADATA PAGE LAYOUT
*************************************************************************/
/*
 * Heap Meta data page structure
 *
 */
typedef struct _heapmeta {
    DBMETA dbmeta; /* 00-71: Generic meta-data header. */

    db_pgno_t curregion;         /* 72-75: Current region pgno. */
    uint32_t nregions;           /* 76-79: Number of regions. */
    uint32_t gbytes;             /* 80-83: GBytes for fixed size heap. */
    uint32_t bytes;              /* 84-87: Bytes for fixed size heap. */
    uint32_t region_size;        /* 88-91: Max region size. */
    uint32_t unused2[92];        /* 92-459: Unused space.*/
    uint32_t crypto_magic;       /* 460-463: Crypto magic number */
    uint32_t trash[3];           /* 464-475: Trash space - Do not use */
    uint8_t iv[DB_IV_BYTES];    /* 476-495: Crypto IV */
    uint8_t chksum[DB_MAC_KEY]; /* 496-511: Page chksum */

    /*
     * Minimum page size is 512.
     */
} HEAPMETA;

/************************************************************************
 QUEUE METADATA PAGE LAYOUT
 ************************************************************************/
/*
 * QAM Meta data page structure
 *
 */
typedef struct _qmeta33 {
    DBMETA dbmeta; /* 00-71: Generic meta-data header. */

    uint32_t first_recno; /* 72-75: First not deleted record. */
    uint32_t cur_recno;   /* 76-79: Next recno to be allocated. */
    uint32_t re_len;      /* 80-83: Fixed-length record length. */
    uint32_t re_pad;      /* 84-87: Fixed-length record pad. */
    uint32_t rec_page;    /* 88-91: Records Per Page. */
    uint32_t page_ext;    /* 92-95: Pages per extent */

    uint32_t unused[91];         /* 96-459: Unused space */
    uint32_t crypto_magic;       /* 460-463: Crypto magic number */
    uint32_t trash[3];           /* 464-475: Trash space - Do not use */
    uint8_t iv[DB_IV_BYTES];    /* 476-495: Crypto IV */
    uint8_t chksum[DB_MAC_KEY]; /* 496-511: Page chksum */
                                 /*
     * Minimum page size is 512.
     */
} QMETA33, QMETA;

/*
 * DBMETASIZE is a constant used by __db_file_setup and struct db->verify
 * as a buffer which is guaranteed to be larger than any possible
 * metadata page size and smaller than any disk sector.
 */
#define DBMETASIZE 512

/************************************************************************
 BTREE/HASH MAIN PAGE LAYOUT
 ************************************************************************/
/*
 *	+-----------------------------------+
 *	|    lsn    |   pgno    | prev pgno |
 *	+-----------------------------------+
 *	| next pgno |  entries  | hf offset |
 *	+-----------------------------------+
 *	|   level   |   type    |   chksum  |
 *	+-----------------------------------+
 *	|    iv     |   index   | free -->  |
 *	+-----------+-----------------------+
 *	|	 F R E E A R E A            |
 *	+-----------------------------------+
 *	|              <-- free |   item    |
 *	+-----------------------------------+
 *	|   item    |   item    |   item    |
 *	+-----------------------------------+
 *
 * sizeof(PAGE) == 26 bytes + possibly 20 bytes of checksum and possibly
 * 16 bytes of IV (+ 2 bytes for alignment), and the following indices
 * are guaranteed to be two-byte aligned.  If we aren't doing crypto or
 * checksumming the bytes are reclaimed for data storage.
 *
 * For hash and btree leaf pages, index items are paired, e.g., inp[0] is the
 * key for inp[1]'s data.  All other types of pages only contain single items.
 */
typedef struct __pg_chksum {
    uint8_t unused[2]; /* 26-27: For alignment */
    uint8_t chksum[4]; /* 28-31: Checksum */
} PG_CHKSUM;

typedef struct __pg_crypto {
    uint8_t unused[2];          /* 26-27: For alignment */
    uint8_t chksum[DB_MAC_KEY]; /* 28-47: Checksum */
    uint8_t iv[DB_IV_BYTES];    /* 48-63: IV */
                                 /* !!!
     * Must be 16-byte aligned for crypto
     */
} PG_CRYPTO;

typedef struct _db_page {
    struct db_lsn lsn;          /* 00-07: Log sequence number. */
    db_pgno_t pgno;      /* 08-11: Current page number. */
    db_pgno_t prev_pgno; /* 12-15: Previous page number. */
    db_pgno_t next_pgno; /* 16-19: Next page number. */
    db_indx_t entries;   /* 20-21: Number of items on the page. */
    db_indx_t hf_offset; /* 22-23: High free byte page offset. */

    /*
     * The btree levels are numbered from the leaf to the root, starting
     * with 1, so the leaf is level 1, its parent is level 2, and so on.
     * We maintain this level on all btree pages, but the only place that
     * we actually need it is on the root page.  It would not be difficult
     * to hide the byte on the root page once it becomes an internal page,
     * so we could get this byte back if we needed it for something else.
     */
#define LEAFLEVEL 1
#define MAXBTREELEVEL 255
    uint8_t level; /*    24: Btree tree level. */
    uint8_t type;  /*    25: Page type. */
} PAGE;

/*
 * With many compilers sizeof(PAGE) == 28, while SIZEOF_PAGE == 26.
 * We add in other things directly after the page header and need
 * the SIZEOF_PAGE.  When giving the sizeof(), many compilers will
 * pad it out to the next 4-byte boundary.
 */
#define SIZEOF_PAGE 26
/*
 * Page header length (offset to first index).
 * DB_AM_ENCRYPT always implies DB_AM_CHKSUM so that must come first.
 */
static inline uint16_t p_overhead(const struct db *dbp)
{
    return (uint16_t)(SIZEOF_PAGE +
        (f_isset(dbp->flags, DB_AM_ENCRYPT) ? sizeof(PG_CRYPTO) :
         f_isset(dbp->flags, DB_AM_CHKSUM) ? sizeof(PG_CHKSUM) : 0));
}

/* Both PAGE and HEAPPG have the same index-table layout. */
static inline db_indx_t *p_inp(const struct db *dbp, void *pg)
{
    void *offsets = (uint8_t *)pg + p_overhead(dbp);

    /* The three header lengths are 26, 32 and 64 bytes. */
    assert((uintptr_t)offsets % sizeof(db_indx_t) == 0);
    return (db_indx_t *)offsets;
}

static inline uint8_t *p_iv(const struct db *dbp, PAGE *pg)
{
    return f_isset(dbp->flags, DB_AM_ENCRYPT) ?
        (uint8_t *)pg + SIZEOF_PAGE + SSZA(PG_CRYPTO, iv) : NULL;
}

static inline uint8_t *p_chksum(const struct db *dbp, PAGE *pg)
{
    if (f_isset(dbp->flags, DB_AM_ENCRYPT))
        return (uint8_t *)pg + SIZEOF_PAGE + SSZA(PG_CRYPTO, chksum);
    if (f_isset(dbp->flags, DB_AM_CHKSUM))
        return (uint8_t *)pg + SIZEOF_PAGE + SSZA(PG_CHKSUM, chksum);
    return NULL;
}

/* PAGE field accessors. */
static inline struct db_lsn page_get_lsn(const PAGE *pg)
{
    return pg->lsn;
}

static inline struct db_lsn page_set_lsn(PAGE *pg, struct db_lsn value)
{
    return pg->lsn = value;
}

static inline struct db_lsn *page_lsn_ref(PAGE *pg)
{
    return &pg->lsn;
}

static inline db_pgno_t page_get_pgno(const PAGE *pg)
{
    return pg->pgno;
}

static inline db_pgno_t page_set_pgno(PAGE *pg, db_pgno_t value)
{
    return pg->pgno = value;
}

static inline db_pgno_t *page_pgno_ref(PAGE *pg)
{
    return &pg->pgno;
}

static inline db_pgno_t page_get_prev_pgno(const PAGE *pg)
{
    return pg->prev_pgno;
}

static inline db_pgno_t page_set_prev_pgno(PAGE *pg, db_pgno_t value)
{
    return pg->prev_pgno = value;
}

static inline db_pgno_t *page_prev_pgno_ref(PAGE *pg)
{
    return &pg->prev_pgno;
}

static inline db_pgno_t page_get_next_pgno(const PAGE *pg)
{
    return pg->next_pgno;
}

static inline db_pgno_t page_set_next_pgno(PAGE *pg, db_pgno_t value)
{
    return pg->next_pgno = value;
}

static inline db_pgno_t *page_next_pgno_ref(PAGE *pg)
{
    return &pg->next_pgno;
}

static inline db_indx_t page_get_entries(const PAGE *pg)
{
    return pg->entries;
}

static inline db_indx_t page_set_entries(PAGE *pg, db_indx_t value)
{
    return pg->entries = value;
}

static inline db_indx_t page_add_entries(PAGE *pg, db_indx_t value)
{
    return pg->entries += value;
}

static inline db_indx_t page_inc_entries(PAGE *pg)
{
    return ++pg->entries;
}

static inline db_indx_t page_dec_entries(PAGE *pg)
{
    return --pg->entries;
}

static inline db_indx_t page_postinc_entries(PAGE *pg)
{
    return pg->entries++;
}

static inline db_indx_t page_postdec_entries(PAGE *pg)
{
    return pg->entries--;
}

static inline db_indx_t *page_entries_ref(PAGE *pg)
{
    return &pg->entries;
}

static inline db_indx_t page_get_hf_offset(const PAGE *pg)
{
    return pg->hf_offset;
}

static inline db_indx_t page_set_hf_offset(PAGE *pg, db_indx_t value)
{
    return pg->hf_offset = value;
}

static inline db_indx_t page_add_hf_offset(PAGE *pg, db_indx_t value)
{
    return pg->hf_offset += value;
}

static inline db_indx_t page_sub_hf_offset(PAGE *pg, db_indx_t value)
{
    return pg->hf_offset -= value;
}

static inline db_indx_t *page_hf_offset_ref(PAGE *pg)
{
    return &pg->hf_offset;
}

static inline uint8_t page_get_level(const PAGE *pg)
{
    return pg->level;
}

static inline uint8_t page_set_level(PAGE *pg, uint8_t value)
{
    return pg->level = value;
}

static inline uint8_t page_get_type(const PAGE *pg)
{
    return pg->type;
}

static inline uint8_t page_set_type(PAGE *pg, uint8_t value)
{
    return pg->type = value;
}


/************************************************************************
 HEAP PAGE LAYOUT
 ************************************************************************/
#define HEAPPG_NORMAL 26
#define HEAPPG_CHKSUM 48
#define HEAPPG_SEC 64

/*
 *	+0-----------2------------4-----------6-----------7+
 *	|                        lsn                       |
 *	+-------------------------+------------------------+
 *	|           pgno          |         unused0        |
 *      +-------------+-----------+-----------+------------+
 *	|  high_indx  | free_indx |  entries  |  hf offset |
 *	+-------+-----+-----------+-----------+------------+
 *	|unused2|type |  unused3  |      ...chksum...      |
 *	+-------+-----+-----------+------------------------+
 *	|  ...iv...   |   offset table / free space map    |
 *	+-------------+------------------------------------+
 *	|free->	 	F R E E A R E A                    |
 *	+--------------------------------------------------+
 *	|                <-- free |          item          |
 *	+-------------------------+------------------------+
 *	|           item          |          item          |
 *	+-------------------------+------------------------+
 *
 * The page layout of both heap internal and data pages.  If not using
 * crypto, iv will be overwritten with data.  If not using checksumming,
 * unused3 and chksum will also be overwritten with data and data will start at
 * 26.  Note that this layout lets us re-use a lot of the PAGE element macros
 * defined above.
 */
typedef struct _heappg {
    struct db_lsn lsn;                  /* 00-07: Log sequence number. */
    db_pgno_t pgno;              /* 08-11: Current page number. */
    uint32_t high_pgno;          /* 12-15: Highest page in region. */
    uint16_t high_indx;         /* 16-17: Highest index in the offset table. */
    db_indx_t free_indx;         /* 18-19: First available index. */
    db_indx_t entries;           /* 20-21: Number of items on the page. */
    db_indx_t hf_offset;         /* 22-23: High free byte page offset. */
    uint8_t unused2[1];         /*    24: Unused. */
    uint8_t type;               /*    25: Page type. */
    uint8_t unused3[2];         /* 26-27: Never used, just checksum alignment. */
    uint8_t chksum[DB_MAC_KEY]; /* 28-47: Checksum */
    uint8_t iv[DB_IV_BYTES];    /* 48-63: IV */
} HEAPPG;

/* Accessors for heap pages, without aliasing them as PAGE. */
static inline struct db_lsn heap_page_get_lsn(const HEAPPG *pg)
{
    return pg->lsn;
}

static inline struct db_lsn heap_page_set_lsn(HEAPPG *pg, struct db_lsn value)
{
    return pg->lsn = value;
}

static inline struct db_lsn *heap_page_lsn_ref(HEAPPG *pg)
{
    return &pg->lsn;
}

static inline uint8_t heap_page_get_type(const HEAPPG *pg)
{
    return pg->type;
}

static inline db_indx_t heap_page_get_entries(const HEAPPG *pg)
{
    return pg->entries;
}

/* Match the old page_init(..., PGNO_INVALID, PGNO_INVALID, 0, type).
 * In particular, do not change the LSN or the checksum/IV bytes.
 */
static inline void heap_page_init(HEAPPG *pg, uint32_t pg_size,
    db_pgno_t n, uint8_t type)
{
    pg->pgno = n;
    pg->high_pgno = PGNO_INVALID;
    pg->high_indx = 0;
    pg->free_indx = 0;
    pg->entries = 0;
    pg->hf_offset = (db_indx_t)pg_size;
    pg->unused2[0] = 0;
    pg->type = type;
}

static inline db_indx_t *heap_page_offsettbl(const struct db *dbp, HEAPPG *pg)
{
    return p_inp(dbp, pg);
}

static inline void *heap_page_entry(const struct db *dbp, HEAPPG *pg,
    ptrdiff_t indx)
{
    return (uint8_t *)pg + heap_page_offsettbl(dbp, pg)[indx];
}

static inline int heap_page_space(const struct db *dbp, const HEAPPG *pg,
    db_pgno_t n)
{
    const uint8_t *map = (const uint8_t *)pg + p_overhead(dbp);
    return (map[n / 4] >> (2 * (n % 4))) & 3;
}

static inline void heap_page_setspace(const struct db *dbp, HEAPPG *pg,
    db_pgno_t n, int b)
{
    uint8_t *map = (uint8_t *)pg + p_overhead(dbp);
    unsigned int shift = 2 * (n % 4);
    map[n / 4] &= (uint8_t)~(3U << shift);
    map[n / 4] |= (uint8_t)((b & 3) << shift);
}

/* Define first possible data page for heap, 0 is metapage, 1 is region page */
#define FIRST_HEAP_RPAGE 1
#define FIRST_HEAP_DPAGE 2

typedef struct __heaphdr {
#define HEAP_RECSPLIT 0x01 /* Heap data record is split */
#define HEAP_RECFIRST 0x02 /* First piece of a split record */
#define HEAP_RECLAST 0x04  /* Last piece of a split record */
    uint8_t flags;        /* 00: Flags describing record. */
    uint8_t unused;       /* 01: Padding. */
    uint16_t size;        /* 02-03: The size of the stored data piece. */
} HEAPHDR;

typedef struct __heaphdrsplt {
    HEAPHDR std_hdr;    /* 00-03: The standard data header */
    uint32_t tsize;     /* 04-07: Total record size, 1st piece only */
    db_pgno_t nextpg;   /* 08-11: RID.pgno of the next record piece */
    db_indx_t nextindx; /* 12-13: RID.indx of the next record piece */
    uint16_t unused;   /* 14-15: Padding. */
} HEAPSPLITHDR;

#define HEAP_HDRSIZE(hdr) (f8_isset(((hdr))->flags, HEAP_RECSPLIT) ? sizeof(HEAPSPLITHDR) : sizeof(HEAPHDR))

#define HEAPPG_SZ(dbp)                                                                             \
    (f_isset(((dbp))->flags, DB_AM_ENCRYPT)  ? HEAPPG_SEC                                                   \
     : f_isset(((dbp))->flags, DB_AM_CHKSUM) ? HEAPPG_CHKSUM                                                \
                                    : HEAPPG_NORMAL)

/* Each byte in the bitmap describes 4 pages (2 bits per page.) */
#define HEAP_REGION_COUNT(dbp, size) (((size) - HEAPPG_SZ(dbp)) * 4)
#define HEAP_DEFAULT_REGION_MAX(dbp) (HEAP_REGION_COUNT(dbp, (uint32_t)8 * 1024))
#define HEAP_REGION_SIZE(dbp) (((HEAP *)(dbp)->heap_internal)->region_size)

/* Figure out which region a given page belongs to. */
#define HEAP_REGION_PGNO(dbp, p)                                                                   \
    ((((p) - 1) / (HEAP_REGION_SIZE(dbp) + 1)) * (HEAP_REGION_SIZE(dbp) + 1) + 1)
/* Translate a region pgno to region number */
#define HEAP_REGION_NUM(dbp, pgno) ((((pgno) - 1) / (HEAP_REGION_SIZE((dbp)) + 1)) + 1)
/*
 * Given an internal heap page and page number relative to that page, return the
 * bits from map describing free space on the nth page.  Each byte in the map
 * describes 4 pages. Point at the correct byte and mask the correct 2 bits.
 */
#define HEAP_SPACE(dbp, pg, n) (HEAP_SPACEMAP((dbp), (pg))[(n) / 4] >> (2 * ((n) % 4)) & 3)

#define HEAP_SETSPACE(dbp, pg, n, b)                                                               \
    do {                                                                                           \
        HEAP_SPACEMAP((dbp), (pg))[(n) / 4] &= ~(3 << (2 * ((n) % 4)));                            \
        HEAP_SPACEMAP((dbp), (pg))[(n) / 4] |= ((b & 3) << (2 * ((n) % 4)));                       \
    } while (0)

/* Return the bitmap describing free space on heap data pages. */
#define HEAP_SPACEMAP(dbp, pg) ((uint8_t *)p_inp((dbp), (pg)))

/* Return the offset table for a heap data page. */
#define HEAP_OFFSETTBL(dbp, pg) p_inp((dbp), (pg))

/*
 * Calculate the % of a page a given size occupies and translate that to the
 * corresponding bitmap value.
 */
#define HEAP_CALCSPACEBITS(dbp, sz, space)                                                         \
    do {                                                                                           \
        (space) = 100 * (sz) / (dbp)->pgsize;                                                      \
        if ((space) <= HEAP_PG_FULL_PCT)                                                           \
            (space) = HEAP_PG_FULL;                                                                \
        else if ((space) <= HEAP_PG_GT66_PCT)                                                      \
            (space) = HEAP_PG_GT66;                                                                \
        else if ((space) <= HEAP_PG_GT33_PCT)                                                      \
            (space) = HEAP_PG_GT33;                                                                \
        else                                                                                       \
            (space) = HEAP_PG_LT33;                                                                \
    } while (0)

/* Return the amount of free space on a heap data page. */
#define HEAP_FREESPACE(dbp, p)                                                                     \
    (page_get_hf_offset(p) - HEAPPG_SZ(dbp) -                                                                 \
     (page_get_entries(p) == 0 ? 0 : ((HEAP_HIGHINDX(p) + 1) * sizeof(db_indx_t))))

/* The maximum amount of data that can fit on an empty heap data page. */
#define HEAP_MAXDATASIZE(dbp) ((dbp)->pgsize - HEAPPG_SZ(dbp) - sizeof(db_indx_t))

#define HEAP_FREEINDX(p) (((HEAPPG *)p)->free_indx)
#define HEAP_HIGHINDX(p) (((HEAPPG *)p)->high_indx)

/* True if we have a page that deals with heap */
#define HEAPTYPE(h) (page_get_type(h) == P_HEAPMETA || page_get_type(h) == P_HEAP || page_get_type(h) == P_IHEAP)

/************************************************************************
 QUEUE MAIN PAGE LAYOUT
 ************************************************************************/
/*
 * Sizes of page below.  Used to reclaim space if not doing
 * crypto or checksumming.  If you change the QPAGE below you
 * MUST adjust this too.
 */
#define QPAGE_NORMAL 28
#define QPAGE_CHKSUM 48
#define QPAGE_SEC 64

typedef struct _qpage {
    struct db_lsn lsn;                  /* 00-07: Log sequence number. */
    db_pgno_t pgno;              /* 08-11: Current page number. */
    uint32_t unused0[3];         /* 12-23: Unused. */
    uint8_t unused1[1];         /*    24: Unused. */
    uint8_t type;               /*    25: Page type. */
    uint8_t unused2[2];         /* 26-27: Unused. */
    uint8_t chksum[DB_MAC_KEY]; /* 28-47: Checksum */
    uint8_t iv[DB_IV_BYTES];    /* 48-63: IV */
} QPAGE;

/* Accessors for queue pages. */
static inline struct db_lsn qpage_set_lsn(QPAGE *pg, struct db_lsn value)
{
    return pg->lsn = value;
}

static inline struct db_lsn *qpage_lsn_ref(QPAGE *pg)
{
    return &pg->lsn;
}

#define QPAGE_SZ(dbp)                                                                              \
    (f_isset(((dbp))->flags, DB_AM_ENCRYPT)  ? QPAGE_SEC                                                    \
     : f_isset(((dbp))->flags, DB_AM_CHKSUM) ? QPAGE_CHKSUM                                                 \
                                    : QPAGE_NORMAL)
/*
 * !!!
 * The next_pgno and prev_pgno fields are not maintained for btree and recno
 * internal pages.  Doing so only provides a minor performance improvement,
 * it's hard to do when deleting internal pages, and it increases the chance
 * of deadlock during deletes and splits because we have to re-link pages at
 * more than the leaf level.
 *
 * !!!
 * The btree/recno access method needs db_recno_t bytes of space on the root
 * page to specify how many records are stored in the tree.  (The alternative
 * is to store the number of records in the meta-data page, which will create
 * a second hot spot in trees being actively modified, or recalculate it from
 * the BINTERNAL fields on each access.)  Overload the PREV_PGNO field.
 */
static inline db_recno_t re_nrec(const PAGE *pg)
{
    if (pg->type == P_IBTREE || pg->type == P_IRECNO)
        return pg->prev_pgno;
    return pg->type == P_LBTREE ? pg->entries / 2 : pg->entries;
}
static inline void re_nrec_adj(PAGE *pg, db_recno_t adj)
{
    pg->prev_pgno += adj;
}
static inline void re_nrec_set(PAGE *pg, db_recno_t n)
{
    pg->prev_pgno = n;
}

/*
 * Initialize a page.
 *
 * !!!
 * Don't modify the page's LSN, code depends on it being unchanged after a
 * page_init call.
 */
static inline void page_init(PAGE *pg, uint32_t pg_size, db_pgno_t n, db_pgno_t pg_prev,
    db_pgno_t pg_next, uint8_t btl, uint8_t pg_type)
{
    pg->pgno = n;
    pg->prev_pgno = pg_prev;
    pg->next_pgno = pg_next;
    pg->entries = 0;
    pg->hf_offset = (db_indx_t)pg_size;
    pg->level = btl;
    pg->type = pg_type;
}

/* First free byte. */
static inline size_t loffset(const struct db *dbp, const PAGE *pg)
{
    return p_overhead(dbp) + pg->entries *sizeof(db_indx_t);
}

/* Free space on a regular page. */
static inline size_t p_freespace(const struct db *dbp, const PAGE *pg)
{
    return pg->hf_offset - loffset(dbp, pg);
}

/*
 * Return the address of the item at indx.  Btree and heap items are
 * placed on four-byte boundaries; hash items may be byte-aligned.
 * The caller must know the item format before choosing a pointed-to type.
 */
static inline void *p_entry(const struct db *dbp, PAGE *pg, ptrdiff_t indx)
{
    return (uint8_t *)pg + p_inp(dbp, pg)[indx];
}

/************************************************************************
 OVERFLOW PAGE LAYOUT
 ************************************************************************/

/*
 * Overflow items are referenced by HOFFPAGE and BOVERFLOW structures, which
 * store a page number (the first page of the overflow item) and a length
 * (the total length of the overflow item).  The overflow item consists of
 * some number of overflow pages, linked by the next_pgno field of the page.
 * A next_pgno field of PGNO_INVALID flags the end of the overflow item.
 *
 * Overflow page overloads:
 *	The amount of overflow data stored on each page is stored in the
 *	hf_offset field.
 *
 *	Before 4.3 the implementation reference counted overflow items as it
 *	once was possible for them to be promoted onto btree internal pages.
 *	The reference count is stored in the entries field.
 */
#define OV_LEN(p) (((PAGE *)p)->hf_offset)
#define OV_REF(p) (((PAGE *)p)->entries)

/* Maximum number of bytes that you can put on an overflow page. */
static inline uint32_t p_maxspace(const struct db *dbp, uint32_t psize)
{
    return psize - p_overhead(dbp);
}

/* Free space on an overflow page. */
static inline uint32_t p_ovflspace(const struct db *dbp, uint32_t psize, const PAGE *pg)
{
    return p_maxspace(dbp, psize) - pg->hf_offset;
}

/************************************************************************
 HASH PAGE LAYOUT
 ************************************************************************/

/* Each index references a group of bytes on the page. */
#define H_KEYDATA 1   /* Key/data item. */
#define H_DUPLICATE 2 /* Duplicate key/data item. */
#define H_OFFPAGE 3   /* Overflow key/data item. */
#define H_OFFDUP 4    /* Overflow page of duplicates. */

/*
 * !!!
 * Items on hash pages are (potentially) unaligned, so we can never cast the
 * (page + offset) pointer to an HKEYDATA, HOFFPAGE or HOFFDUP structure, as
 * we do with B+tree on-page structures.  Because we frequently want the type
 * field, it requires no alignment, and it's in the same location in all three
 * structures, there's a pair of macros.
 */
#define HPAGE_PTYPE(p) (*(uint8_t *)(p))
#define HPAGE_TYPE(dbp, pg, indx) HPAGE_PTYPE(p_entry(dbp, pg, indx))

/*
 * The first and second types are H_KEYDATA and H_DUPLICATE, represented
 * by the HKEYDATA structure:
 *
 *	+-----------------------------------+
 *	|    type   | key/data ...          |
 *	+-----------------------------------+
 *
 * For duplicates, the data field encodes duplicate elements in the data
 * field:
 *
 *	+---------------------------------------------------------------+
 *	|    type   | len1 | element1 | len1 | len2 | element2 | len2   |
 *	+---------------------------------------------------------------+
 *
 * Thus, by keeping track of the offset in the element, we can do both
 * backward and forward traversal.
 */
typedef struct _hkeydata {
    uint8_t type;    /*    00: Page type. */
    uint8_t data[1]; /* Variable length key/data item. */
} HKEYDATA;
#define HKEYDATA_DATA(p) (((uint8_t *)p) + SSZA(HKEYDATA, data))

/*
 * The length of any HKEYDATA item. Note that indx is an element index,
 * not a PAIR index.
 */
#define LEN_HITEM(dbp, pg, pgsize, indx)                                                           \
    (((indx) == 0 ? (pgsize) : (p_inp(dbp, pg)[(indx) - 1])) - (p_inp(dbp, pg)[indx]))

#define LEN_HKEYDATA(dbp, pg, psize, indx)                                                         \
    (db_indx_t)(LEN_HITEM(dbp, pg, psize, indx) - HKEYDATA_SIZE(0))

/*
 * Page space required to add a new HKEYDATA item to the page, with and
 * without the index value.
 */
#define HKEYDATA_SIZE(len) ((len) + SSZA(HKEYDATA, data))
#define HKEYDATA_PSIZE(len) (HKEYDATA_SIZE(len) + sizeof(db_indx_t))

/* Put a HKEYDATA item at the location referenced by a page entry. */
#define PUT_HKEYDATA(pe, kd, len, etype)                                                           \
    {                                                                                              \
        ((HKEYDATA *)(pe))->type = etype;                                                          \
        memcpy((uint8_t *)(pe) + sizeof(uint8_t), kd, len);                                      \
    }

/*
 * Macros the describe the page layout in terms of key-data pairs.
 */
#define H_NUMPAIRS(pg) (page_get_entries(pg) / 2)
#define H_KEYINDEX(indx) (indx)
#define H_DATAINDEX(indx) ((indx) + 1)
/* Hash pairs retain their byte-oriented interface. */
static inline uint8_t *H_PAIRKEY(const struct db *dbp, PAGE *pg, ptrdiff_t indx)
{
    return (uint8_t *)p_entry(dbp, pg, indx);
}

static inline uint8_t *H_PAIRDATA(const struct db *dbp, PAGE *pg, ptrdiff_t indx)
{
    return (uint8_t *)p_entry(dbp, pg, indx + 1);
}

#define H_PAIRSIZE(dbp, pg, psize, indx)                                                           \
    (LEN_HITEM(dbp, pg, psize, H_KEYINDEX(indx)) + LEN_HITEM(dbp, pg, psize, H_DATAINDEX(indx)))
#define LEN_HDATA(dbp, p, psize, indx) LEN_HKEYDATA(dbp, p, psize, H_DATAINDEX(indx))
#define LEN_HKEY(dbp, p, psize, indx) LEN_HKEYDATA(dbp, p, psize, H_KEYINDEX(indx))

/*
 * The third type is the H_OFFPAGE, represented by the HOFFPAGE structure:
 */
typedef struct _hoffpage {
    uint8_t type;      /*    00: Page type and delete flag. */
    uint8_t unused[3]; /* 01-03: Padding, unused. */
    db_pgno_t pgno;     /* 04-07: Offpage page number. */
    uint32_t tlen;      /* 08-11: Total length of item. */
} HOFFPAGE;

#define HOFFPAGE_PGNO(p) (((uint8_t *)p) + SSZ(HOFFPAGE, pgno))
#define HOFFPAGE_TLEN(p) (((uint8_t *)p) + SSZ(HOFFPAGE, tlen))

/*
 * Page space required to add a new HOFFPAGE item to the page, with and
 * without the index value.
 */
#define HOFFPAGE_SIZE (sizeof(HOFFPAGE))
#define HOFFPAGE_PSIZE (HOFFPAGE_SIZE + sizeof(db_indx_t))

/*
 * The fourth type is H_OFFDUP represented by the HOFFDUP structure:
 */
typedef struct _hoffdup {
    uint8_t type;      /*    00: Page type and delete flag. */
    uint8_t unused[3]; /* 01-03: Padding, unused. */
    db_pgno_t pgno;     /* 04-07: Offpage page number. */
} HOFFDUP;
#define HOFFDUP_PGNO(p) (((uint8_t *)p) + SSZ(HOFFDUP, pgno))

/*
 * Page space required to add a new HOFFDUP item to the page, with and
 * without the index value.
 */
#define HOFFDUP_SIZE (sizeof(HOFFDUP))

/************************************************************************
 BTREE PAGE LAYOUT
 ************************************************************************/

/* Each index references a group of bytes on the page. */
#define B_KEYDATA 1   /* Key/data item. */
#define B_DUPLICATE 2 /* Duplicate key/data item. */
#define B_OVERFLOW 3  /* Overflow key/data item. */

/*
 * We have to store a deleted entry flag in the page.   The reason is complex,
 * but the simple version is that we can't delete on-page items referenced by
 * a cursor -- the return order of subsequent insertions might be wrong.  The
 * delete flag is an overload of the top bit of the type byte.
 */
#define B_DELETE (0x80)
static inline uint8_t b_dclr(uint8_t *t)
{
    return *t &= (uint8_t)~B_DELETE;
}
static inline uint8_t b_dset(uint8_t *t)
{
    return *t |= B_DELETE;
}
static inline int b_disset(int t)
{
    return t & B_DELETE;
}

static inline int b_type(int t)
{
    return t & ~B_DELETE;
}
static inline uint8_t b_tset(uint8_t *t, int type)
{
    return *t = (uint8_t)b_type(type);
}
static inline uint8_t b_tset_deleted(uint8_t *t, int type)
{
    return *t = (uint8_t)(type | B_DELETE);
}

/*
 * The first type is B_KEYDATA, represented by the BKEYDATA structure:
 */
typedef struct _bkeydata {
    db_indx_t len;    /* 00-01: Key/data item length. */
    uint8_t type;    /*    02: Page type AND DELETE FLAG. */
    uint8_t data[1]; /* Variable length key/data item. */
} BKEYDATA;

/* Get a BKEYDATA item for a specific index. */
static inline BKEYDATA *get_bkeydata(const struct db *dbp, PAGE *pg, ptrdiff_t indx)
{
    return (BKEYDATA *)p_entry(dbp, pg, indx);
}

/*
 * Page space required to add a new BKEYDATA item to the page, with and
 * without the index value.  The (uint16_t) cast avoids warnings: DB_ALIGN
 * casts to uintmax_t, the cast converts it to a small integral type so we
 * don't get complaints when we assign the final result to an integral type
 * smaller than uintmax_t.
 */
static inline uint16_t bkeydata_size(size_t len)
{
    return (uint16_t)DB_ALIGN(len + SSZA(BKEYDATA, data), sizeof(uint32_t));
}
static inline size_t bkeydata_psize(size_t len)
{
    return bkeydata_size(len) + sizeof(db_indx_t);
}

/*
 * The second and third types are B_DUPLICATE and B_OVERFLOW, represented
 * by the BOVERFLOW structure.
 */
typedef struct _boverflow {
    db_indx_t unused1; /* 00-01: Padding, unused. */
    uint8_t type;     /*    02: Page type AND DELETE FLAG. */
    uint8_t unused2;  /*    03: Padding, unused. */
    db_pgno_t pgno;    /* 04-07: Next page number. */
    uint32_t tlen;     /* 08-11: Total length of item. */
} BOVERFLOW;

/* Get a BOVERFLOW item for a specific index. */
static inline BOVERFLOW *get_boverflow(const struct db *dbp, PAGE *pg, ptrdiff_t indx)
{
    return (BOVERFLOW *)p_entry(dbp, pg, indx);
}

/*
 * Page space required to add a new BOVERFLOW item to the page, with and
 * without the index value.
 */
#define BOVERFLOW_SIZE ((uint16_t)DB_ALIGN(sizeof(BOVERFLOW), sizeof(uint32_t)))
#define BOVERFLOW_PSIZE (BOVERFLOW_SIZE + sizeof(db_indx_t))

static inline uint16_t bitem_size(const BKEYDATA *bk)
{
    return b_type(bk->type) != B_KEYDATA ? BOVERFLOW_SIZE : bkeydata_size(bk->len);
}

static inline size_t bitem_psize(const BKEYDATA *bk)
{
    return b_type(bk->type) != B_KEYDATA ? BOVERFLOW_PSIZE : bkeydata_psize(bk->len);
}

/*
 * Btree leaf and hash page layouts group indices in sets of two, one for the
 * key and one for the data.  Everything else does it in sets of one to save
 * space.  Use the following macros so that it's real obvious what's going on.
 */
#define O_INDX 1
#define P_INDX 2

/************************************************************************
 BTREE INTERNAL PAGE LAYOUT
 ************************************************************************/

/*
 * Btree internal entry.
 */
typedef struct _binternal {
    db_indx_t len;    /* 00-01: Key/data item length. */
    uint8_t type;    /*    02: Page type AND DELETE FLAG. */
    uint8_t unused;  /*    03: Padding, unused. */
    db_pgno_t pgno;   /* 04-07: Page number of referenced page. */
    db_recno_t nrecs; /* 08-11: Subtree record count. */
    uint8_t data[1]; /* Variable length key item. */
} BINTERNAL;

/* Get a BINTERNAL item for a specific index. */
static inline BINTERNAL *get_binternal(const struct db *dbp, PAGE *pg, ptrdiff_t indx)
{
    return (BINTERNAL *)p_entry(dbp, pg, indx);
}

/*
 * Page space required to add a new BINTERNAL item to the page, with and
 * without the index value.
 */
static inline uint16_t binternal_size(size_t len)
{
    return (uint16_t)DB_ALIGN(len + SSZA(BINTERNAL, data), sizeof(uint32_t));
}
static inline size_t binternal_psize(size_t len)
{
    return binternal_size(len) + sizeof(db_indx_t);
}

/************************************************************************
 RECNO INTERNAL PAGE LAYOUT
 ************************************************************************/

/*
 * The recno internal entry.
 */
typedef struct _rinternal {
    db_pgno_t pgno;   /* 00-03: Page number of referenced page. */
    db_recno_t nrecs; /* 04-07: Subtree record count. */
} RINTERNAL;

/* Get a RINTERNAL item for a specific index. */
static inline RINTERNAL *get_rinternal(const struct db *dbp, PAGE *pg, ptrdiff_t indx)
{
    return (RINTERNAL *)p_entry(dbp, pg, indx);
}

/*
 * Page space required to add a new RINTERNAL item to the page, with and
 * without the index value.
 */
#define RINTERNAL_SIZE (uint16_t) DB_ALIGN(sizeof(RINTERNAL), sizeof(uint32_t))
#define RINTERNAL_PSIZE (RINTERNAL_SIZE + sizeof(db_indx_t))

typedef struct __pglist {
    db_pgno_t pgno, next_pgno;
    struct db_lsn lsn;
} db_pglist_t;

#if defined(__cplusplus)
}
#endif

#endif /* !_DB_PAGE_H_ */
