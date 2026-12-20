#include <stddef.h>
#include <stdint.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _hmac_ext_h_
#define _hmac_ext_h_

#if defined(__cplusplus)
extern "C" {
#endif

void __db_chksum(void *, uint8_t *, size_t, uint8_t *, uint8_t *);
void __db_derive_mac(uint8_t *, size_t, uint8_t *);
int __db_check_chksum(struct __env *, void *, DB_CIPHER *, uint8_t *, void *, size_t, int);
void __db_SHA1Transform(uint32_t *, unsigned char *);
void __db_SHA1Init(SHA1_CTX *);
void __db_SHA1Update(SHA1_CTX *, unsigned char *, size_t);
void __db_SHA1Final(unsigned char *, SHA1_CTX *);

#if defined(__cplusplus)
}
#endif
#endif /* !_hmac_ext_h_ */
