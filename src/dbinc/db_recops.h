#ifndef DB_RECOPS_H
#define DB_RECOPS_H

typedef enum {
    DB_TXN_ABORT=0,			/* Public. */
    DB_TXN_APPLY=1,			/* Public. */
    DB_TXN_BACKWARD_ROLL=3,		/* Public. */
    DB_TXN_FORWARD_ROLL=4,		/* Public. */
    DB_TXN_OPENFILES=5,		/* Internal. */
    DB_TXN_POPENFILES=6,		/* Internal. */
    DB_TXN_PRINT=7,			/* Public. */
    DB_TXN_LOG_VERIFY=8		/* Internal. */
} db_recops;

#endif // guard
