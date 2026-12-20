#ifndef DB_VERSION_H
#define DB_VERSION_H

/*
 * Berkeley struct db version information.
 */
#define	DB_VERSION_FAMILY	11
#define	DB_VERSION_RELEASE	2
#define	DB_VERSION_MAJOR	2026
#define	DB_VERSION_MINOR	0
#define	DB_VERSION_PATCH	9
/*
 * DB_CALVER is the calver.org release identity of this fork (YYYY.0M[.MICRO]),
 * distinct from the frozen 5.3.37 above which is only the format/ABI compat
 * level.  Use this to identify the community fork; use the MAJOR/MINOR/PATCH
 * triplet for format/ABI compatibility decisions.
 */
#define	DB_CALVER	"2026.10.7.3"
#define	DB_VERSION_STRING	"libdb 2026.10.7.3 (November 4, 2026)"
#define	DB_VERSION_FULL_STRING	"libdb 2026.10.7.3 (November 4, 2026)"

#if defined(__cplusplus)
extern "C" {
#endif

char *db_version (int *, int *, int *);
char *db_full_version (int *, int *, int *, int *, int *);

#if defined(__cplusplus)
}
#endif

#endif
