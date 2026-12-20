#ifndef DB_LIMITS_H
#define DB_LIMITS_H

// GID == Global Transaction ID
// We set the size of our global transaction id (gid) to be 
// 128 in order to match that defined by the XA X/Open standard.
#define	DB_GID_SIZE	128

#endif
