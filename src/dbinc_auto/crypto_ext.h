#include <stddef.h>
#include <stdint.h>
/* DO NOT EDIT: automatically built by dist/s_include. */
#ifndef _crypto_ext_h_
#define _crypto_ext_h_

#if defined(__cplusplus)
extern "C" {
#endif

int __aes_setup(struct __env *, DB_CIPHER *);
unsigned int __aes_adj_size(size_t);
int __aes_close(struct __env *, void *);
int __aes_decrypt(struct __env *, void *, void *, uint8_t *, size_t);
int __aes_encrypt(struct __env *, void *, void *, uint8_t *, size_t);
int __aes_init(struct __env *, DB_CIPHER *);
int __crypto_env_close(struct __env *);
int __crypto_env_refresh(struct __env *);
int __crypto_algsetup(struct __env *, DB_CIPHER *, uint32_t, int);
int __crypto_decrypt_meta(struct __env *, struct db *, uint8_t *, int);
int __crypto_set_passwd(struct __env *, struct __env *);
int __db_generate_iv(struct __env *, uint32_t *);
int __db_rijndaelKeySetupEnc(u32 *, const u8 *, int);
int __db_rijndaelKeySetupDec(u32 *, const u8 *, int);
void __db_rijndaelEncrypt(u32 *, int, const u8 *, u8 *);
void __db_rijndaelDecrypt(u32 *, int, const u8 *, u8 *);
void __db_rijndaelEncryptRound(const u32 *, int, u8 *, int);
void __db_rijndaelDecryptRound(const u32 *, int, u8 *, int);
int __db_makeKey(keyInstance *, int, int, char *);
int __db_cipherInit(cipherInstance *, int, char *);
int __db_blockEncrypt(cipherInstance *, keyInstance *, uint8_t *, size_t, uint8_t *);
int __db_padEncrypt(cipherInstance *, keyInstance *, uint8_t *, int, uint8_t *);
int __db_blockDecrypt(cipherInstance *, keyInstance *, uint8_t *, size_t, uint8_t *);
int __db_padDecrypt(cipherInstance *, keyInstance *, uint8_t *, int, uint8_t *);
int __db_cipherUpdateRounds(cipherInstance *, keyInstance *, uint8_t *, int, uint8_t *, int);

#if defined(__cplusplus)
}
#endif
#endif /* !_crypto_ext_h_ */
