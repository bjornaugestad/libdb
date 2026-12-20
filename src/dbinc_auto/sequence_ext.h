#include <stdint.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _sequence_ext_h_
#define _sequence_ext_h_

#include "dbinc/db_sequence.h"
#include "dbinc/db_sequence_stat.h"

#if defined(__cplusplus)
extern "C" {
#endif

int __seq_stat(struct db_sequence *, struct db_sequence_stat **, uint32_t);
int __seq_stat_print(struct db_sequence *, uint32_t);
const FN *__db_get_seq_flags_fn(void);

#if defined(__cplusplus)
}
#endif
#endif /* !_sequence_ext_h_ */
