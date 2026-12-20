#include "dbinc/db_dbt.h"
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2005, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

extern DbRecord DbRecord_base;			/* Initialized structure. */

/*
 * Prototypes
 */
extern int	DbRecord_discard(DbRecord *);
extern int	DbRecord_init(const struct db_dbt *, const struct db_dbt *, DbRecord *);
extern void	DbRecord_print(DbRecord *, FILE *);
extern int	DbRecord_read(unsigned long, DbRecord *);
extern int	DbRecord_search_field_name(char *, char *, OPERATOR);
extern int	DbRecord_search_field_number(unsigned int, char *, OPERATOR);
extern int	compare_double(struct db *, const struct db_dbt *, const struct db_dbt *);
extern int	compare_string(struct db *, const struct db_dbt *, const struct db_dbt *);
extern int	compare_ulong(struct db *, const struct db_dbt *, const struct db_dbt *);
extern int	csv_env_close(void);
extern int	csv_env_open(const char *, int);
extern int	csv_secondary_close(void);
extern int	csv_secondary_open(void);
extern int	entry_print(void *, size_t, uint32_t);
extern int	field_cmp_double(void *, void *, OPERATOR);
extern int	field_cmp_re(void *, void *, OPERATOR);
extern int	field_cmp_string(void *, void *, OPERATOR);
extern int	field_cmp_ulong(void *, void *, OPERATOR);
extern int	input_load(input_fmt, unsigned long);
extern int	query(char *, int *);
extern int	query_interactive(void);
extern int	secondary_callback(struct db *, const struct db_dbt *, const struct db_dbt *, struct db_dbt *);
extern int	strtod_err(char *, double *);
extern int	strtoul_err(char *, unsigned long *);
