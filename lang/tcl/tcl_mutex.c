#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2004, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#include "db_config.h"

#include "db_int.h"
#include <tcl.h>
#include "dbinc/tcl_db.h"

#ifdef CONFIG_TEST
/*
 *      Implements dbenv->mutex_alloc method.
 */
int
tcl_Mutex(interp, objc, objv, dbenv)
    Tcl_Interp *interp;		/* Interpreter */
    int objc;			/* How many arguments? */
    Tcl_Obj *CONST objv[];		/* The argument objects */
    DB_ENV *dbenv;			/* Environment */
{
    static const char *which[] = {
        "-process_only",
        "-self_block",
        NULL
    };
    enum which {
        PROCONLY,
        SELFBLOCK
    };
    int arg, i, result, ret;
    uint32_t flags;
    db_mutex_t indx;
    Tcl_Obj *res;

    result = TCL_OK;
    flags = 0;
    Tcl_ResetResult(interp);
    if (objc < 2) {
        Tcl_WrongNumArgs(interp, 2, objv,
            "-proccess_only | -self_block");
        return TCL_ERROR;
    }

    i = 2;
    while (i < objc) {
        /*
         * If there is an arg, make sure it is the right one.
         */
        if (Tcl_GetIndexFromObj(interp, objv[i], which, "option",
            TCL_EXACT, &arg) != TCL_OK)
            return (IS_HELP(objv[i]));
        i++;
        switch ((enum which)arg) {
        case PROCONLY:
            flags |= DB_MUTEX_PROCESS_ONLY;
            break;
        case SELFBLOCK:
            flags |= DB_MUTEX_SELF_BLOCK;
            break;
        }
    }
    res = NULL;
    ret = dbenv->mutex_alloc(dbenv, flags, &indx);
    if (ret != 0) {
        result = _ReturnSetup(interp, ret, DB_RETOK_STD(ret),
            "mutex_alloc");
        Tcl_SetResult(interp, "allocation failed", TCL_STATIC);
    } else {
        res = Tcl_NewWideIntObj((Tcl_WideInt)indx);
        Tcl_SetObjResult(interp, res);
    }
    return result;
}

/*
 *      Implements dbenv->mutex_free method.
 */
int
tcl_MutFree(interp, objc, objv, dbenv)
    Tcl_Interp *interp;		/* Interpreter */
    int objc;			/* How many arguments? */
    Tcl_Obj *CONST objv[];		/* The argument objects */
    DB_ENV *dbenv;			/* Environment */
{
    int result, ret;
    Tcl_WideInt tmp;
    db_mutex_t indx;

    if (objc != 3) {
        Tcl_WrongNumArgs(interp, 3, objv, "mutexid");
        return TCL_ERROR;
    }
    if ((result = Tcl_GetWideIntFromObj(interp, objv[2], &tmp)) != TCL_OK)
        return result;
    indx = (db_mutex_t)tmp;
    ret = dbenv->mutex_free(dbenv, indx);
    return (_ReturnSetup(interp, ret, DB_RETOK_STD(ret), "env mutex_free"));
}

/*
 *      Implements dbenv->mutex_get_* methods.
 */
int
tcl_MutGet(interp, dbenv, op)
    Tcl_Interp *interp;		/* Interpreter */
    DB_ENV *dbenv;			/* Environment */
    int op;				/* Which item to get */
{
    Tcl_Obj *res;
    uint32_t val;
    int result, ret;

    res = NULL;
    val = 0;
    ret = 0;

    switch (op) {
    case DBTCL_MUT_ALIGN:
        ret = dbenv->mutex_get_align(dbenv, &val);
        break;
    case DBTCL_MUT_INCR:
        ret = dbenv->mutex_get_increment(dbenv, &val);
        break;
    case DBTCL_MUT_INIT:
        ret = dbenv->mutex_get_init(dbenv, &val);
        break;
    case DBTCL_MUT_MAX:
        ret = dbenv->mutex_get_max(dbenv, &val);
        break;
    case DBTCL_MUT_TAS:
        ret = dbenv->mutex_get_tas_spins(dbenv, &val);
        break;
    default:
        return TCL_ERROR;
    }
    if ((result = _ReturnSetup(interp, ret, DB_RETOK_STD(ret),
        "mutex_get")) == TCL_OK) {
        res = Tcl_NewLongObj((long)val);
        Tcl_SetObjResult(interp, res);
    }
    return result;
}

/*
 *      Implements dbenv->mutex_lock method.
 */
int
tcl_MutLock(interp, objc, objv, dbenv)
    Tcl_Interp *interp;		/* Interpreter */
    int objc;			/* How many arguments? */
    Tcl_Obj *CONST objv[];		/* The argument objects */
    DB_ENV *dbenv;			/* Environment */
{
    int result, ret;
    Tcl_WideInt tmp;
    db_mutex_t indx;

    if (objc != 3) {
        Tcl_WrongNumArgs(interp, 3, objv, "mutexid");
        return TCL_ERROR;
    }
    if ((result = Tcl_GetWideIntFromObj(interp, objv[2], &tmp)) != TCL_OK)
        return result;
    indx = (db_mutex_t)tmp;
    ret = dbenv->mutex_lock(dbenv, indx);
    return (_ReturnSetup(interp, ret, DB_RETOK_STD(ret), "env mutex_lock"));
}

/*
 *      Implements dbenv->mutex_set methods.
 */
int
tcl_MutSet(interp, obj, dbenv, op)
    Tcl_Interp *interp;		/* Interpreter */
    Tcl_Obj *obj;			/* The argument object */
    DB_ENV *dbenv;			/* Environment */
    int op;				/* Which item to set */
{
    int result, ret;
    uint32_t val;

    if ((result = _GetUInt32(interp, obj, &val)) != TCL_OK)
        return result;
    switch (op) {
    case DBTCL_MUT_ALIGN:
        ret = dbenv->mutex_set_align(dbenv, val);
        break;
    case DBTCL_MUT_INCR:
        ret = dbenv->mutex_set_increment(dbenv, val);
        break;
    case DBTCL_MUT_INIT:
        ret = dbenv->mutex_set_init(dbenv, val);
        break;
    case DBTCL_MUT_MAX:
        ret = dbenv->mutex_set_max(dbenv, val);
        break;
    case DBTCL_MUT_TAS:
        ret = dbenv->mutex_set_tas_spins(dbenv, val);
        break;
    default:
        return TCL_ERROR;
    }
    return (_ReturnSetup(interp, ret, DB_RETOK_STD(ret), "env mutex_set"));
}

/*
 *      Implements dbenv->mutex_stat method.
 */
int
tcl_MutStat(interp, objc, objv, dbenv)
    Tcl_Interp *interp;		/* Interpreter */
    int objc;			/* How many arguments? */
    Tcl_Obj *CONST objv[];		/* The argument objects */
    DB_ENV *dbenv;			/* Environment */
{
    DB_MUTEX_STAT *sp;
    Tcl_Obj *res;
    uint32_t flag;
    int result, ret;
    char *arg;

    result = TCL_OK;
    flag = 0;

    if (objc > 3) {
        Tcl_WrongNumArgs(interp, 2, objv, "?-clear?");
        return TCL_ERROR;
    }

    if (objc == 3) {
        arg = Tcl_GetStringFromObj(objv[2], NULL);
        if (strcmp(arg, "-clear") == 0)
            flag = DB_STAT_CLEAR;
        else {
            Tcl_SetResult(interp,
                "db stat: unknown arg", TCL_STATIC);
            return TCL_ERROR;
        }
    }

    _debug_check();
    ret = dbenv->mutex_stat(dbenv, &sp, flag);
    result = _ReturnSetup(interp, ret, DB_RETOK_STD(ret), "mutex stat");
    if (result == TCL_ERROR)
        return result;

    res = Tcl_NewObj();
    MAKE_STAT_LIST("Mutex align", sp->st_mutex_align);
    MAKE_STAT_LIST("Mutex TAS spins", sp->st_mutex_tas_spins);
    MAKE_STAT_LIST("Initial mutex count", sp->st_mutex_init);
    MAKE_STAT_LIST("Mutex count", sp->st_mutex_cnt);
    MAKE_STAT_LIST("Mutex max", sp->st_mutex_max);
    MAKE_STAT_LIST("Free mutexes", sp->st_mutex_free);
    MAKE_STAT_LIST("Mutexes in use", sp->st_mutex_inuse);
    MAKE_STAT_LIST("Max in use", sp->st_mutex_inuse_max);
    MAKE_STAT_LIST("Mutex region size", sp->st_regsize);
    MAKE_STAT_LIST("Mutex region max", sp->st_regmax);
    MAKE_WSTAT_LIST("Number of region waits", sp->st_region_wait);
    MAKE_WSTAT_LIST("Number of region no waits", sp->st_region_nowait);
    Tcl_SetObjResult(interp, res);

    /*
     * The 'error' label is used by the MAKE_STAT_LIST macro.
     * Therefore we cannot remove it, and also we know that
     * sp is allocated at that time.
     */
error:	free(dbenv->env, sp);
    return result;
}

/*
 *      Implements dbenv->mutex_stat_print method.
 */
int
tcl_MutStatPrint(interp, objc, objv, dbenv)
    Tcl_Interp *interp;		/* Interpreter */
    int objc;			/* How many arguments? */
    Tcl_Obj *CONST objv[];		/* The argument objects */
    DB_ENV *dbenv;			/* Environment */
{
    static const char *mutstatprtopts[] = {
        "-all",
        "-clear",
         NULL
    };
    enum mutstatprtopts {
        MUTSTATPRTALL,
        MUTSTATPRTCLEAR
    };
    uint32_t flag;
    int i, optindex, result, ret;

    result = TCL_OK;
    flag = 0;
    i = 2;

    while (i < objc) {
        if (Tcl_GetIndexFromObj(interp, objv[i], mutstatprtopts,
            "option", TCL_EXACT, &optindex) != TCL_OK) {
            result = IS_HELP(objv[i]);
            goto error;
        }
        i++;
        switch ((enum mutstatprtopts)optindex) {
        case MUTSTATPRTALL:
            flag |= DB_STAT_ALL;
            break;
        case MUTSTATPRTCLEAR:
            flag |= DB_STAT_CLEAR;
            break;
        }
        if (result != TCL_OK)
            break;
    }
    if (result != TCL_OK)
        goto error;

    _debug_check();
    ret = dbenv->mutex_stat_print(dbenv, flag);
    result = _ReturnSetup(interp,
        ret, DB_RETOK_STD(ret), "dbenv mutex_stat_print");
error:
    return result;
}

/*
 *      Implements dbenv->mutex_unlock method.
 */
int
tcl_MutUnlock(interp, objc, objv, dbenv)
    Tcl_Interp *interp;		/* Interpreter */
    int objc;			/* How many arguments? */
    Tcl_Obj *CONST objv[];		/* The argument objects */
    DB_ENV *dbenv;			/* Environment */
{
    int result, ret;
    Tcl_WideInt tmp;
    db_mutex_t indx;

    if (objc != 3) {
        Tcl_WrongNumArgs(interp, 3, objv, "mutexid");
        return TCL_ERROR;
    }
    if ((result = Tcl_GetWideIntFromObj(interp, objv[2], &tmp)) != TCL_OK)
        return result;
    indx = (db_mutex_t)tmp;
    ret = dbenv->mutex_unlock(dbenv, indx);
    return (_ReturnSetup(interp, ret, DB_RETOK_STD(ret),
        "env mutex_unlock"));
}
#endif
