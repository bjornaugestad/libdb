/*
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 1996, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 */

/*
 * This file contains unused functions that are referenced by the
 * SQLite parser.  If one of these functions is actually invoked, it
 * indicates that the SQL input contains syntax that is unsupported
 * by this program.  Functions that we expect to be called by the
 * parser are in another compilation unit, buildpt.c.
 */

#include <stdio.h>
#include "db_sql_codegen.h"

/*
 * unsupported: The universal "unsupported syntax" error reporter.  In
 * most cases we'll have a parser context in hand when calling this
 * function, and the error message can be passed back to the caller by
 * setting it in the parser context.  Sometimes, however, we don't
 * have the context.  In all such cases, I expect that a subsequent
 * invocation of unsupported() will have the context and report the
 * error through the context.  Probably we could safely ignore these
 * context-less calls, but for now we'll go with a fallback of simply
 * printing the error message directly from here.
 *
 * The advantage of reporting the error through the parser context is
 * that, when the error message eventually gets printed, it will call
 * out a line number where the error was encountered.  We don't have
 * that information here, but it could be made available if this turns
 * out to be a problem.  Also, setting an error in the parser context
 * causes the program to exit after reporting the error.  Again, we
 * could do that here, but it would be ugly.
 */
static void unsupported(pParse, fname) Parse *pParse;
char *fname;
{
    static char *fmt = "Unsupported SQL syntax (%s)\n";

    if (pParse)
        sqlite3ErrorMsg(pParse, fmt, fname);
    else
        fprintf(stderr, fmt, fname);
}

void sqlite3AddCheckConstraint(Parse *pParse,   /* Parsing context */
                               Expr *pCheckExpr /* The check expression */
)
{
    unsupported(pParse, "AddCheckConstraint");
}

void sqlite3AddCollateType(Parse *pParse, Token *pToken)
{
    unsupported(pParse, "AddCollateType");
}

void sqlite3AddDefaultValue(Parse *pParse, Expr *pExpr)
{
    unsupported(pParse, "AddDefaultValue");
}

void sqlite3AddNotNull(Parse *pParse, int onError)
{
    unsupported(pParse, "AddNotNull");
}

void sqlite3AlterBeginAddColumn(Parse *pParse, SrcList *pSrc)
{
    unsupported(pParse, "AlterBeginAddColumn");
}

void sqlite3AlterFinishAddColumn(Parse *pParse, Token *pColDef)
{
    unsupported(pParse, "AlterFinishAddColumn");
}

void sqlite3AlterRenameTable(Parse *pParse, /* Parser context. */
                             SrcList *pSrc, /* The table to rename. */
                             Token *pName   /* The new table name. */
)
{
    unsupported(pParse, "AlterRenameTable");
}

void sqlite3Analyze(Parse *pParse, Token *pName1, Token *pName2)
{
    unsupported(pParse, "Analyze");
}

void sqlite3Attach(Parse *pParse, Expr *p, Expr *pDbname, Expr *pKey)
{
    unsupported(pParse, "Attach");
}

void sqlite3BeginTransaction(Parse *pParse, int type)
{
    unsupported(pParse, "BeginTransaction");
}

void sqlite3BeginTrigger(
    Parse *pParse,       /* The parse context of the CREATE TRIGGER statement */
    Token *pName1,       /* The name of the trigger */
    Token *pName2,       /* The name of the trigger */
    int tr_tm,           /* One of TK_BEFORE, TK_AFTER, TK_INSTEAD */
    int op,              /* One of TK_INSERT, TK_UPDATE, TK_DELETE */
    IdList *pColumns,    /* column list if this is an UPDATE OF trigger */
    SrcList *pTableName, /* The name of the table/view the trigger applies to */
    Expr *pWhen,         /* WHEN clause */
    int isTemp,          /* True if the TEMPORARY keyword is present */
    int noErr            /* Suppress errors if the trigger already exists */
)
{
    unsupported(pParse, "BeginTrigger");
}

void sqlite3CommitTransaction(Parse *pParse)
{
    unsupported(pParse, "CommitTransaction");
}

void sqlite3CreateView(Parse *pParse,   /* The parsing context */
                       Token *pBegin,   /* The CREATE token that begins the statement */
                       Token *pName1,   /* The token that holds the name of the view */
                       Token *pName2,   /* The token that holds the name of the view */
                       Select *pSelect, /* A SELECT statement that will become the new view */
                       int isTemp,      /* TRUE for a TEMPORARY view */
                       int noErr        /* Suppress error messages if VIEW already exists */
)
{
    unsupported(pParse, "CreateView");
}

void sqlite3DeleteFrom(Parse *pParse,     /* The parser context */
                       SrcList *pTabList, /* The table from which we should delete things */
                       Expr *pWhere       /* The WHERE clause.  May be null */
)
{
    unsupported(pParse, "DeleteFrom");
}

void sqlite3DeleteTriggerStep(TriggerStep *pTriggerStep)
{
    unsupported(0, "DeleteTriggerStep");
}

void sqlite3Detach(Parse *pParse, Expr *pDbname)
{
    unsupported(pParse, "Detach");
}

void sqlite3DropIndex(Parse *pParse, SrcList *pName, int ifExists)
{
    unsupported(pParse, "DropIndex");
}

void sqlite3DropTable(Parse *pParse, SrcList *pName, int isView, int noErr)
{
    unsupported(pParse, "DropTable");
}

void sqlite3DropTrigger(Parse *pParse, SrcList *pName, int noErr)
{
    unsupported(pParse, "DropTrigger");
}

void sqlite3ExprAssignVarNumber(Parse *pParse, Expr *pExpr)
{
    unsupported(pParse, "ExprAssignVarNumber");
}

void sqlite3ExprDelete(Expr *p)
{
    unsupported(0, "ExprDelete");
}

Expr *sqlite3ExprFunction(Parse *pParse, ExprList *pList, Token *pToken)
{
    unsupported(pParse, "ExprFunction");
    return NULL;
}

void sqlite3ExprListDelete(ExprList *pList)
{
    unsupported(0, "ExprListDelete");
}

Expr *sqlite3ExprSetColl(Parse *pParse, Expr *pExpr, Token *pName)
{
    unsupported(pParse, "ExprSetColl");
    return NULL;
}

void sqlite3ExprSetHeight(Expr *p)
{
    unsupported(0, "ExprSetHeight");
}

void sqlite3ExprSpan(Expr *pExpr, Token *pLeft, Token *pRight)
{
    unsupported(0, "ExprSpan");
}

void sqlite3FinishTrigger(Parse *pParse,          /* Parser context */
                          TriggerStep *pStepList, /* The triggered program */
                          Token *pAll /* Token that describes the complete CREATE TRIGGER */
)
{
    unsupported(pParse, "FinishTrigger");
}

IdList *sqlite3IdListAppend(sqlite3 *db, IdList *pList, Token *pToken)
{
    unsupported(0, "IdListAppend");
    return NULL;
}

void sqlite3IdListDelete(IdList *pList)
{
    unsupported(0, "IdListDelete");
}

void sqlite3Insert(Parse *pParse,     /* Parser context */
                   SrcList *pTabList, /* Name of table into which we are inserting */
                   ExprList *pList,   /* List of values to be inserted */
                   Select *pSelect,   /* A SELECT statement to use as the data source */
                   IdList *pColumn,   /* Column names corresponding to IDLIST. */
                   int onError        /* How to handle constraint errors */
)
{
    unsupported(pParse, "Insert");
}

int sqlite3JoinType(Parse *pParse, Token *pA, Token *pB, Token *pC)
{
    unsupported(pParse, "JoinType");
    return 0;
}

Expr *sqlite3PExpr(Parse *pParse,      /* Parsing context */
                   int op,             /* Expression opcode */
                   Expr *pLeft,        /* Left operand */
                   Expr *pRight,       /* Right operand */
                   const Token *pToken /* Argument token */
)
{
    unsupported(pParse, "PExpr");
    return NULL;
}

void sqlite3Pragma(Parse *pParse, Token *pId1, /* First part of [database.]id field */
                   Token *pId2,                /* Second part of [database.]id field, or NULL */
                   Token *pValue,              /* Token for <value>, or NULL */
                   int minusFlag               /* True if a '-' sign preceded <value> */
)
{
    unsupported(pParse, "Pragma");
}

Expr *sqlite3RegisterExpr(Parse *pParse, Token *pToken)
{
    unsupported(pParse, "RegisterExpr");
    return NULL;
}

void sqlite3Reindex(Parse *pParse, Token *pName1, Token *pName2)
{
    unsupported(pParse, "Reindex");
}

void sqlite3RollbackTransaction(Parse *pParse)
{
    unsupported(pParse, "RollbackTransaction");
}

int sqlite3Select(Parse *pParse,     /* The parser context */
                  Select *p,         /* The SELECT statement being coded. */
                  SelectDest *pDest, /* What to do with the query results */
                  Select *pParent,   /* Another SELECT for which this is a sub-query */
                  int parentTab,     /* Index in pParent->pSrc of this query */
                  int *pParentAgg,   /* True if pParent uses aggregate functions */
                  char *aff          /* If eDest is SRT_Union, the affinity string */
)
{
    unsupported(pParse, "Select");
    return 0;
}

void sqlite3SelectDelete(Select *p)
{
    unsupported(0, "SelectDelete");
}

Select *sqlite3SelectNew(Parse *pParse,      /* Parsing context */
                         ExprList *pEList,   /* which columns to include in the result */
                         SrcList *pSrc,      /* the FROM clause -- which tables to scan */
                         Expr *pWhere,       /* the WHERE clause */
                         ExprList *pGroupBy, /* the GROUP BY clause */
                         Expr *pHaving,      /* the HAVING clause */
                         ExprList *pOrderBy, /* the ORDER BY clause */
                         int isDistinct,     /* true if the DISTINCT keyword is present */
                         Expr *pLimit,       /* LIMIT value.  NULL means not used */
                         Expr *pOffset       /* OFFSET value.  NULL means no offset */
)
{
    unsupported(pParse, NULL);
    return NULL;
}

SrcList *
sqlite3SrcListAppendFromTerm(Parse *pParse,     /* Parsing context */
                             SrcList *p,        /* The left part of the FROM clause already seen */
                             Token *pTable,     /* Name of the table to add to the FROM clause */
                             Token *pDatabase,  /* Name of the database containing pTable */
                             Token *pAlias,     /* The right-hand side of the AS subexpression */
                             Select *pSubquery, /* A subquery used in place of a table name */
                             Expr *pOn,         /* The ON clause of a join */
                             IdList *pUsing     /* The USING clause of a join */
)
{
    unsupported(pParse, "SrcListAppendFromTerm");
    return NULL;
}

void sqlite3SrcListDelete(SrcList *pList)
{
    unsupported(0, "SrcListDelete");
}

void sqlite3SrcListShiftJoinType(SrcList *p)
{
    unsupported(0, "SrcListShiftJoinType");
}

TriggerStep *sqlite3TriggerDeleteStep(sqlite3 *db,       /* Database connection */
                                      Token *pTableName, /* The table from which rows are deleted */
                                      Expr *pWhere       /* The WHERE clause */
)
{
    unsupported(0, "TriggerDeleteStep");
    return NULL;
}

TriggerStep *
sqlite3TriggerInsertStep(sqlite3 *db,       /* The database connection */
                         Token *pTableName, /* Name of the table into which we insert */
                         IdList *pColumn,   /* List of columns in pTableName to insert into */
                         ExprList *pEList,  /* The VALUE clause: a list of values to be inserted */
                         Select *pSelect,   /* A SELECT statement that supplies values */
                         int orconf /* The conflict algorithm (OE_Abort, OE_Replace, etc.) */
)
{
    unsupported(0, "TriggerInsertStep");
    return NULL;
}

TriggerStep *sqlite3TriggerSelectStep(sqlite3 *db, Select *pSelect)
{
    unsupported(0, "TriggerSelectStep");
    return NULL;
}

TriggerStep *
sqlite3TriggerUpdateStep(sqlite3 *db,       /* The database connection */
                         Token *pTableName, /* Name of the table to be updated */
                         ExprList *pEList,  /* The SET clause: list of column and new values */
                         Expr *pWhere,      /* The WHERE clause */
                         int orconf         /* The conflict algorithm. (OE_Abort, OE_Ignore, etc) */
)
{
    unsupported(0, "TriggerUpdateStep");
    return NULL;
}

void sqlite3Update(Parse *pParse,      /* The parser context */
                   SrcList *pTabList,  /* The table in which we should change things */
                   ExprList *pChanges, /* Things to be changed */
                   Expr *pWhere,       /* The WHERE clause.  May be null */
                   int onError         /* How to handle constraint errors */
)
{
    unsupported(pParse, "Update");
}

void sqlite3Vacuum(Parse *pParse)
{
    unsupported(pParse, "Vacuum");
}

void sqlite3VtabArgExtend(Parse *pParse, Token *p)
{
    unsupported(pParse, "VtabArgExtend");
}

void sqlite3VtabArgInit(Parse *pParse)
{
    unsupported(pParse, "VtabArgInit");
}

void sqlite3VtabBeginParse(Parse *pParse,     /* Parsing context */
                           Token *pName1,     /* Name of new table, or database name */
                           Token *pName2,     /* Name of new table or NULL */
                           Token *pModuleName /* Name of the module for the virtual table */
)
{
    unsupported(pParse, "VtabBeginParse");
}

void sqlite3VtabFinishParse(Parse *pParse, Token *pEnd)
{
    unsupported(pParse, "VtabFinishParse");
}

void sqlite3DeleteTable(Table *pTable)
{
    unsupported(0, "DeleteTable");
}

void sqlite3DeleteTrigger(Trigger *pTrigger)
{
    unsupported(0, "DeleteTrigger");
}
