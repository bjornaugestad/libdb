#include <errno.h>
#include <stdio.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1997, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include <dirent.h>
#define NAMLEN(dirent) strlen((dirent)->d_name)

#include "db_int.h"

/*
 *	Return a list of the files in a directory.
 */
int __os_dirlist(struct __env *env, const char *dir, int returndir, char ***namesp, int *cntp)
{
    DB_ENV *dbenv;
    struct dirent *dp;
    DIR *dirp;
    struct stat sb;
    int arraysz, cnt, ret;
    char **names, buf[DB_MAXPATHLEN];

    *namesp = NULL;
    *cntp = 0;

    dbenv = env == NULL ? NULL : env->env_dbenv;

    if (dbenv != NULL && fld_isset(dbenv->verbose, DB_VERB_FILEOPS | DB_VERB_FILEOPS_ALL))
        __db_msg(env, DB_STR_A("0159", "fileops: directory list %s", "%s"), dir);

    if (DB_GLOBAL(gl_j_dirlist) != NULL)
        return (DB_GLOBAL(gl_j_dirlist)(dir, namesp, cntp));

    dirp = opendir(CHAR_STAR_CAST dir);
    if (dirp == NULL)
        return (errno);
    names = NULL;
    for (arraysz = cnt = 0; (dp = readdir(dirp)) != NULL;) {
        snprintf(buf, sizeof(buf), "%s/%s", dir, dp->d_name);

        RETRY_CHK(stat(buf, &sb), ret);
        if (ret != 0) {
            /* Ignore entries that no longer exist. */
            if (ret == ENOENT)
                continue;

            goto err;
        }

        /*
         * We return regular files, and optionally return directories
         * (except for dot and dot-dot).
         *
         * Shared memory files are of a different type on QNX, and we
         * return those as well.
         */
        if (!S_ISREG(sb.st_mode)) {
            if (!returndir || !S_ISDIR(sb.st_mode))
                continue;
            if (dp->d_name[0] == '.' &&
                (dp->d_name[1] == '\0' || (dp->d_name[1] == '.' && dp->d_name[2] == '\0')))
                continue;
        }

        if (cnt >= arraysz) {
            arraysz += 100;
            ret = __os_realloc(env, (unsigned int)arraysz * sizeof(names[0]), &names);
            if (ret != 0)
                goto err;
        }
        ret = __os_strdup(env, dp->d_name, &names[cnt]);
        if (ret != 0)
            goto err;
        cnt++;
    }
    (void)closedir(dirp);

    *namesp = names;
    *cntp = cnt;
    return 0;

err:
    if (names != NULL)
        __os_dirfree(names, cnt);
    if (dirp != NULL)
        (void)closedir(dirp);
    return ret;
}

/*
 *	Free the list of files.
 */
void __os_dirfree(char **names, int cnt)
{
    if (DB_GLOBAL(gl_j_dirfree) != NULL)
        DB_GLOBAL(gl_j_dirfree)(names, cnt);
    else {
        while (cnt > 0)
            free(names[--cnt]);
        free(names);
    }
}
