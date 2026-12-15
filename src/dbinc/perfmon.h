/*-
 * See the file LICENSE for redistribution information.
 *
 * Copyright (c) 2010, 2013 Oracle and/or its affiliates.  All rights reserved.
 *
 * $Id$
 */

#ifndef _DB_PERFMON_H_
#define _DB_PERFMON_H_

/*******************************************************
 * Oracle Berkeley DB Performance Event Monitoring
 *
 * Some events inside of Oracle Berkeley DB can be 'published'
 * to the operating environment's performance tracing system
 * as they occur. Current support includes
 *	--enable-dtrace
 *		Solaris
 *		Linux (via SystemTap's dtrace wrappers)
 *		Darwin (Mac OS X)
 *		QNX(?)
 *
 ******************************************************/

/*
 * The performance monitoring system can display many of the statistics which
 * are obtainable through the {DB,DB_ENV}->xxx_stat() functions. By default
 * they are excluded. They can be enabled with --enable-perfmon-statistics.
 */
#define STAT_PERFMON1(env, cat, id, a1) NOP_STATEMENT
#define STAT_PERFMON2(env, cat, id, a1, a2) NOP_STATEMENT
#define STAT_PERFMON3(env, cat, id, a1, a2, a3) NOP_STATEMENT

/* Without HAVE_PERFMON or HAVE_STATISTICS these macros map to null bodies. */
#define PERFMON0(env, cat, id) NOP_STATEMENT
#define PERFMON1(env, cat, id, a1) NOP_STATEMENT
#define PERFMON2(env, cat, id, a1, a2) NOP_STATEMENT
#define PERFMON3(env, cat, id, a1, a2, a3) NOP_STATEMENT
#define PERFMON4(env, cat, id, a1, a2, a3, a4) NOP_STATEMENT
#define PERFMON5(env, cat, id, a1, a2, a3, a4, a5) NOP_STATEMENT
#define PERFMON6(env, cat, id, a1, a2, a3, a4, a5, a6) NOP_STATEMENT
#define PERFMON_ENABLED(env, cat, id) FALSE

#endif
