#include "dbinc/db_dbt.h"
#include "dbinc/db_lsn.h"
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2002, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#ifndef _EX_APPREC_H_
#define	_EX_APPREC_H_

#include "ex_apprec_auto.h"

int ex_apprec_mkdir_print
    (DB_ENV *, struct db_dbt *, struct db_lsn *, db_recops);
int ex_apprec_mkdir_recover
    (DB_ENV *, struct db_dbt *, struct db_lsn *, db_recops);
int ex_apprec_init_print (DB_ENV *, DB_DISTAB *);

#endif /* !_EX_APPREC_H_ */
