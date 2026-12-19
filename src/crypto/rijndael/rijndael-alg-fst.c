#include <stdint.h>
/**
 * rijndael-alg-fst.c
 *
 * @version 3.0 (December 2000)
 *
 * Optimised ANSI C code for the Rijndael cipher (now AES)
 *
 * @author Vincent Rijmen <vincent.rijmen@esat.kuleuven.ac.be>
 * @author Antoon Bosselaers <antoon.bosselaers@esat.kuleuven.ac.be>
 * @author Paulo Barreto <paulo.barreto@terra.com.br>
 *
 * This code is hereby placed in the public domain.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS ''AS IS'' AND ANY EXPRESS
 * OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHORS OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR
 * BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE
 * OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE,
 * EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */
#include "db_config.h"

#include "db_int.h"
#include "dbinc/crypto.h"

#include "crypto/rijndael/rijndael-alg-fst.h"

/*
Te0[x] = S [x].[02, 01, 01, 03];
Te1[x] = S [x].[03, 02, 01, 01];
Te2[x] = S [x].[01, 03, 02, 01];
Te3[x] = S [x].[01, 01, 03, 02];
Te4[x] = S [x].[01, 01, 01, 01];

Td0[x] = Si[x].[0e, 09, 0d, 0b];
Td1[x] = Si[x].[0b, 0e, 09, 0d];
Td2[x] = Si[x].[0d, 0b, 0e, 09];
Td3[x] = Si[x].[09, 0d, 0b, 0e];
Td4[x] = Si[x].[01, 01, 01, 01];
*/

static const uint32_t Te0[256] = {
    (unsigned int)0xc66363a5, (unsigned int)0xf87c7c84, (unsigned int)0xee777799, (unsigned int)0xf67b7b8d, (unsigned int)0xfff2f20d,
    (unsigned int)0xd66b6bbd, (unsigned int)0xde6f6fb1, (unsigned int)0x91c5c554, (unsigned int)0x60303050, (unsigned int)0x02010103,
    (unsigned int)0xce6767a9, (unsigned int)0x562b2b7d, (unsigned int)0xe7fefe19, (unsigned int)0xb5d7d762, (unsigned int)0x4dababe6,
    (unsigned int)0xec76769a, (unsigned int)0x8fcaca45, (unsigned int)0x1f82829d, (unsigned int)0x89c9c940, (unsigned int)0xfa7d7d87,
    (unsigned int)0xeffafa15, (unsigned int)0xb25959eb, (unsigned int)0x8e4747c9, (unsigned int)0xfbf0f00b, (unsigned int)0x41adadec,
    (unsigned int)0xb3d4d467, (unsigned int)0x5fa2a2fd, (unsigned int)0x45afafea, (unsigned int)0x239c9cbf, (unsigned int)0x53a4a4f7,
    (unsigned int)0xe4727296, (unsigned int)0x9bc0c05b, (unsigned int)0x75b7b7c2, (unsigned int)0xe1fdfd1c, (unsigned int)0x3d9393ae,
    (unsigned int)0x4c26266a, (unsigned int)0x6c36365a, (unsigned int)0x7e3f3f41, (unsigned int)0xf5f7f702, (unsigned int)0x83cccc4f,
    (unsigned int)0x6834345c, (unsigned int)0x51a5a5f4, (unsigned int)0xd1e5e534, (unsigned int)0xf9f1f108, (unsigned int)0xe2717193,
    (unsigned int)0xabd8d873, (unsigned int)0x62313153, (unsigned int)0x2a15153f, (unsigned int)0x0804040c, (unsigned int)0x95c7c752,
    (unsigned int)0x46232365, (unsigned int)0x9dc3c35e, (unsigned int)0x30181828, (unsigned int)0x379696a1, (unsigned int)0x0a05050f,
    (unsigned int)0x2f9a9ab5, (unsigned int)0x0e070709, (unsigned int)0x24121236, (unsigned int)0x1b80809b, (unsigned int)0xdfe2e23d,
    (unsigned int)0xcdebeb26, (unsigned int)0x4e272769, (unsigned int)0x7fb2b2cd, (unsigned int)0xea75759f, (unsigned int)0x1209091b,
    (unsigned int)0x1d83839e, (unsigned int)0x582c2c74, (unsigned int)0x341a1a2e, (unsigned int)0x361b1b2d, (unsigned int)0xdc6e6eb2,
    (unsigned int)0xb45a5aee, (unsigned int)0x5ba0a0fb, (unsigned int)0xa45252f6, (unsigned int)0x763b3b4d, (unsigned int)0xb7d6d661,
    (unsigned int)0x7db3b3ce, (unsigned int)0x5229297b, (unsigned int)0xdde3e33e, (unsigned int)0x5e2f2f71, (unsigned int)0x13848497,
    (unsigned int)0xa65353f5, (unsigned int)0xb9d1d168, (unsigned int)0x00000000, (unsigned int)0xc1eded2c, (unsigned int)0x40202060,
    (unsigned int)0xe3fcfc1f, (unsigned int)0x79b1b1c8, (unsigned int)0xb65b5bed, (unsigned int)0xd46a6abe, (unsigned int)0x8dcbcb46,
    (unsigned int)0x67bebed9, (unsigned int)0x7239394b, (unsigned int)0x944a4ade, (unsigned int)0x984c4cd4, (unsigned int)0xb05858e8,
    (unsigned int)0x85cfcf4a, (unsigned int)0xbbd0d06b, (unsigned int)0xc5efef2a, (unsigned int)0x4faaaae5, (unsigned int)0xedfbfb16,
    (unsigned int)0x864343c5, (unsigned int)0x9a4d4dd7, (unsigned int)0x66333355, (unsigned int)0x11858594, (unsigned int)0x8a4545cf,
    (unsigned int)0xe9f9f910, (unsigned int)0x04020206, (unsigned int)0xfe7f7f81, (unsigned int)0xa05050f0, (unsigned int)0x783c3c44,
    (unsigned int)0x259f9fba, (unsigned int)0x4ba8a8e3, (unsigned int)0xa25151f3, (unsigned int)0x5da3a3fe, (unsigned int)0x804040c0,
    (unsigned int)0x058f8f8a, (unsigned int)0x3f9292ad, (unsigned int)0x219d9dbc, (unsigned int)0x70383848, (unsigned int)0xf1f5f504,
    (unsigned int)0x63bcbcdf, (unsigned int)0x77b6b6c1, (unsigned int)0xafdada75, (unsigned int)0x42212163, (unsigned int)0x20101030,
    (unsigned int)0xe5ffff1a, (unsigned int)0xfdf3f30e, (unsigned int)0xbfd2d26d, (unsigned int)0x81cdcd4c, (unsigned int)0x180c0c14,
    (unsigned int)0x26131335, (unsigned int)0xc3ecec2f, (unsigned int)0xbe5f5fe1, (unsigned int)0x359797a2, (unsigned int)0x884444cc,
    (unsigned int)0x2e171739, (unsigned int)0x93c4c457, (unsigned int)0x55a7a7f2, (unsigned int)0xfc7e7e82, (unsigned int)0x7a3d3d47,
    (unsigned int)0xc86464ac, (unsigned int)0xba5d5de7, (unsigned int)0x3219192b, (unsigned int)0xe6737395, (unsigned int)0xc06060a0,
    (unsigned int)0x19818198, (unsigned int)0x9e4f4fd1, (unsigned int)0xa3dcdc7f, (unsigned int)0x44222266, (unsigned int)0x542a2a7e,
    (unsigned int)0x3b9090ab, (unsigned int)0x0b888883, (unsigned int)0x8c4646ca, (unsigned int)0xc7eeee29, (unsigned int)0x6bb8b8d3,
    (unsigned int)0x2814143c, (unsigned int)0xa7dede79, (unsigned int)0xbc5e5ee2, (unsigned int)0x160b0b1d, (unsigned int)0xaddbdb76,
    (unsigned int)0xdbe0e03b, (unsigned int)0x64323256, (unsigned int)0x743a3a4e, (unsigned int)0x140a0a1e, (unsigned int)0x924949db,
    (unsigned int)0x0c06060a, (unsigned int)0x4824246c, (unsigned int)0xb85c5ce4, (unsigned int)0x9fc2c25d, (unsigned int)0xbdd3d36e,
    (unsigned int)0x43acacef, (unsigned int)0xc46262a6, (unsigned int)0x399191a8, (unsigned int)0x319595a4, (unsigned int)0xd3e4e437,
    (unsigned int)0xf279798b, (unsigned int)0xd5e7e732, (unsigned int)0x8bc8c843, (unsigned int)0x6e373759, (unsigned int)0xda6d6db7,
    (unsigned int)0x018d8d8c, (unsigned int)0xb1d5d564, (unsigned int)0x9c4e4ed2, (unsigned int)0x49a9a9e0, (unsigned int)0xd86c6cb4,
    (unsigned int)0xac5656fa, (unsigned int)0xf3f4f407, (unsigned int)0xcfeaea25, (unsigned int)0xca6565af, (unsigned int)0xf47a7a8e,
    (unsigned int)0x47aeaee9, (unsigned int)0x10080818, (unsigned int)0x6fbabad5, (unsigned int)0xf0787888, (unsigned int)0x4a25256f,
    (unsigned int)0x5c2e2e72, (unsigned int)0x381c1c24, (unsigned int)0x57a6a6f1, (unsigned int)0x73b4b4c7, (unsigned int)0x97c6c651,
    (unsigned int)0xcbe8e823, (unsigned int)0xa1dddd7c, (unsigned int)0xe874749c, (unsigned int)0x3e1f1f21, (unsigned int)0x964b4bdd,
    (unsigned int)0x61bdbddc, (unsigned int)0x0d8b8b86, (unsigned int)0x0f8a8a85, (unsigned int)0xe0707090, (unsigned int)0x7c3e3e42,
    (unsigned int)0x71b5b5c4, (unsigned int)0xcc6666aa, (unsigned int)0x904848d8, (unsigned int)0x06030305, (unsigned int)0xf7f6f601,
    (unsigned int)0x1c0e0e12, (unsigned int)0xc26161a3, (unsigned int)0x6a35355f, (unsigned int)0xae5757f9, (unsigned int)0x69b9b9d0,
    (unsigned int)0x17868691, (unsigned int)0x99c1c158, (unsigned int)0x3a1d1d27, (unsigned int)0x279e9eb9, (unsigned int)0xd9e1e138,
    (unsigned int)0xebf8f813, (unsigned int)0x2b9898b3, (unsigned int)0x22111133, (unsigned int)0xd26969bb, (unsigned int)0xa9d9d970,
    (unsigned int)0x078e8e89, (unsigned int)0x339494a7, (unsigned int)0x2d9b9bb6, (unsigned int)0x3c1e1e22, (unsigned int)0x15878792,
    (unsigned int)0xc9e9e920, (unsigned int)0x87cece49, (unsigned int)0xaa5555ff, (unsigned int)0x50282878, (unsigned int)0xa5dfdf7a,
    (unsigned int)0x038c8c8f, (unsigned int)0x59a1a1f8, (unsigned int)0x09898980, (unsigned int)0x1a0d0d17, (unsigned int)0x65bfbfda,
    (unsigned int)0xd7e6e631, (unsigned int)0x844242c6, (unsigned int)0xd06868b8, (unsigned int)0x824141c3, (unsigned int)0x299999b0,
    (unsigned int)0x5a2d2d77, (unsigned int)0x1e0f0f11, (unsigned int)0x7bb0b0cb, (unsigned int)0xa85454fc, (unsigned int)0x6dbbbbd6,
    (unsigned int)0x2c16163a,
};
static const uint32_t Te1[256] = {
    (unsigned int)0xa5c66363, (unsigned int)0x84f87c7c, (unsigned int)0x99ee7777, (unsigned int)0x8df67b7b, (unsigned int)0x0dfff2f2,
    (unsigned int)0xbdd66b6b, (unsigned int)0xb1de6f6f, (unsigned int)0x5491c5c5, (unsigned int)0x50603030, (unsigned int)0x03020101,
    (unsigned int)0xa9ce6767, (unsigned int)0x7d562b2b, (unsigned int)0x19e7fefe, (unsigned int)0x62b5d7d7, (unsigned int)0xe64dabab,
    (unsigned int)0x9aec7676, (unsigned int)0x458fcaca, (unsigned int)0x9d1f8282, (unsigned int)0x4089c9c9, (unsigned int)0x87fa7d7d,
    (unsigned int)0x15effafa, (unsigned int)0xebb25959, (unsigned int)0xc98e4747, (unsigned int)0x0bfbf0f0, (unsigned int)0xec41adad,
    (unsigned int)0x67b3d4d4, (unsigned int)0xfd5fa2a2, (unsigned int)0xea45afaf, (unsigned int)0xbf239c9c, (unsigned int)0xf753a4a4,
    (unsigned int)0x96e47272, (unsigned int)0x5b9bc0c0, (unsigned int)0xc275b7b7, (unsigned int)0x1ce1fdfd, (unsigned int)0xae3d9393,
    (unsigned int)0x6a4c2626, (unsigned int)0x5a6c3636, (unsigned int)0x417e3f3f, (unsigned int)0x02f5f7f7, (unsigned int)0x4f83cccc,
    (unsigned int)0x5c683434, (unsigned int)0xf451a5a5, (unsigned int)0x34d1e5e5, (unsigned int)0x08f9f1f1, (unsigned int)0x93e27171,
    (unsigned int)0x73abd8d8, (unsigned int)0x53623131, (unsigned int)0x3f2a1515, (unsigned int)0x0c080404, (unsigned int)0x5295c7c7,
    (unsigned int)0x65462323, (unsigned int)0x5e9dc3c3, (unsigned int)0x28301818, (unsigned int)0xa1379696, (unsigned int)0x0f0a0505,
    (unsigned int)0xb52f9a9a, (unsigned int)0x090e0707, (unsigned int)0x36241212, (unsigned int)0x9b1b8080, (unsigned int)0x3ddfe2e2,
    (unsigned int)0x26cdebeb, (unsigned int)0x694e2727, (unsigned int)0xcd7fb2b2, (unsigned int)0x9fea7575, (unsigned int)0x1b120909,
    (unsigned int)0x9e1d8383, (unsigned int)0x74582c2c, (unsigned int)0x2e341a1a, (unsigned int)0x2d361b1b, (unsigned int)0xb2dc6e6e,
    (unsigned int)0xeeb45a5a, (unsigned int)0xfb5ba0a0, (unsigned int)0xf6a45252, (unsigned int)0x4d763b3b, (unsigned int)0x61b7d6d6,
    (unsigned int)0xce7db3b3, (unsigned int)0x7b522929, (unsigned int)0x3edde3e3, (unsigned int)0x715e2f2f, (unsigned int)0x97138484,
    (unsigned int)0xf5a65353, (unsigned int)0x68b9d1d1, (unsigned int)0x00000000, (unsigned int)0x2cc1eded, (unsigned int)0x60402020,
    (unsigned int)0x1fe3fcfc, (unsigned int)0xc879b1b1, (unsigned int)0xedb65b5b, (unsigned int)0xbed46a6a, (unsigned int)0x468dcbcb,
    (unsigned int)0xd967bebe, (unsigned int)0x4b723939, (unsigned int)0xde944a4a, (unsigned int)0xd4984c4c, (unsigned int)0xe8b05858,
    (unsigned int)0x4a85cfcf, (unsigned int)0x6bbbd0d0, (unsigned int)0x2ac5efef, (unsigned int)0xe54faaaa, (unsigned int)0x16edfbfb,
    (unsigned int)0xc5864343, (unsigned int)0xd79a4d4d, (unsigned int)0x55663333, (unsigned int)0x94118585, (unsigned int)0xcf8a4545,
    (unsigned int)0x10e9f9f9, (unsigned int)0x06040202, (unsigned int)0x81fe7f7f, (unsigned int)0xf0a05050, (unsigned int)0x44783c3c,
    (unsigned int)0xba259f9f, (unsigned int)0xe34ba8a8, (unsigned int)0xf3a25151, (unsigned int)0xfe5da3a3, (unsigned int)0xc0804040,
    (unsigned int)0x8a058f8f, (unsigned int)0xad3f9292, (unsigned int)0xbc219d9d, (unsigned int)0x48703838, (unsigned int)0x04f1f5f5,
    (unsigned int)0xdf63bcbc, (unsigned int)0xc177b6b6, (unsigned int)0x75afdada, (unsigned int)0x63422121, (unsigned int)0x30201010,
    (unsigned int)0x1ae5ffff, (unsigned int)0x0efdf3f3, (unsigned int)0x6dbfd2d2, (unsigned int)0x4c81cdcd, (unsigned int)0x14180c0c,
    (unsigned int)0x35261313, (unsigned int)0x2fc3ecec, (unsigned int)0xe1be5f5f, (unsigned int)0xa2359797, (unsigned int)0xcc884444,
    (unsigned int)0x392e1717, (unsigned int)0x5793c4c4, (unsigned int)0xf255a7a7, (unsigned int)0x82fc7e7e, (unsigned int)0x477a3d3d,
    (unsigned int)0xacc86464, (unsigned int)0xe7ba5d5d, (unsigned int)0x2b321919, (unsigned int)0x95e67373, (unsigned int)0xa0c06060,
    (unsigned int)0x98198181, (unsigned int)0xd19e4f4f, (unsigned int)0x7fa3dcdc, (unsigned int)0x66442222, (unsigned int)0x7e542a2a,
    (unsigned int)0xab3b9090, (unsigned int)0x830b8888, (unsigned int)0xca8c4646, (unsigned int)0x29c7eeee, (unsigned int)0xd36bb8b8,
    (unsigned int)0x3c281414, (unsigned int)0x79a7dede, (unsigned int)0xe2bc5e5e, (unsigned int)0x1d160b0b, (unsigned int)0x76addbdb,
    (unsigned int)0x3bdbe0e0, (unsigned int)0x56643232, (unsigned int)0x4e743a3a, (unsigned int)0x1e140a0a, (unsigned int)0xdb924949,
    (unsigned int)0x0a0c0606, (unsigned int)0x6c482424, (unsigned int)0xe4b85c5c, (unsigned int)0x5d9fc2c2, (unsigned int)0x6ebdd3d3,
    (unsigned int)0xef43acac, (unsigned int)0xa6c46262, (unsigned int)0xa8399191, (unsigned int)0xa4319595, (unsigned int)0x37d3e4e4,
    (unsigned int)0x8bf27979, (unsigned int)0x32d5e7e7, (unsigned int)0x438bc8c8, (unsigned int)0x596e3737, (unsigned int)0xb7da6d6d,
    (unsigned int)0x8c018d8d, (unsigned int)0x64b1d5d5, (unsigned int)0xd29c4e4e, (unsigned int)0xe049a9a9, (unsigned int)0xb4d86c6c,
    (unsigned int)0xfaac5656, (unsigned int)0x07f3f4f4, (unsigned int)0x25cfeaea, (unsigned int)0xafca6565, (unsigned int)0x8ef47a7a,
    (unsigned int)0xe947aeae, (unsigned int)0x18100808, (unsigned int)0xd56fbaba, (unsigned int)0x88f07878, (unsigned int)0x6f4a2525,
    (unsigned int)0x725c2e2e, (unsigned int)0x24381c1c, (unsigned int)0xf157a6a6, (unsigned int)0xc773b4b4, (unsigned int)0x5197c6c6,
    (unsigned int)0x23cbe8e8, (unsigned int)0x7ca1dddd, (unsigned int)0x9ce87474, (unsigned int)0x213e1f1f, (unsigned int)0xdd964b4b,
    (unsigned int)0xdc61bdbd, (unsigned int)0x860d8b8b, (unsigned int)0x850f8a8a, (unsigned int)0x90e07070, (unsigned int)0x427c3e3e,
    (unsigned int)0xc471b5b5, (unsigned int)0xaacc6666, (unsigned int)0xd8904848, (unsigned int)0x05060303, (unsigned int)0x01f7f6f6,
    (unsigned int)0x121c0e0e, (unsigned int)0xa3c26161, (unsigned int)0x5f6a3535, (unsigned int)0xf9ae5757, (unsigned int)0xd069b9b9,
    (unsigned int)0x91178686, (unsigned int)0x5899c1c1, (unsigned int)0x273a1d1d, (unsigned int)0xb9279e9e, (unsigned int)0x38d9e1e1,
    (unsigned int)0x13ebf8f8, (unsigned int)0xb32b9898, (unsigned int)0x33221111, (unsigned int)0xbbd26969, (unsigned int)0x70a9d9d9,
    (unsigned int)0x89078e8e, (unsigned int)0xa7339494, (unsigned int)0xb62d9b9b, (unsigned int)0x223c1e1e, (unsigned int)0x92158787,
    (unsigned int)0x20c9e9e9, (unsigned int)0x4987cece, (unsigned int)0xffaa5555, (unsigned int)0x78502828, (unsigned int)0x7aa5dfdf,
    (unsigned int)0x8f038c8c, (unsigned int)0xf859a1a1, (unsigned int)0x80098989, (unsigned int)0x171a0d0d, (unsigned int)0xda65bfbf,
    (unsigned int)0x31d7e6e6, (unsigned int)0xc6844242, (unsigned int)0xb8d06868, (unsigned int)0xc3824141, (unsigned int)0xb0299999,
    (unsigned int)0x775a2d2d, (unsigned int)0x111e0f0f, (unsigned int)0xcb7bb0b0, (unsigned int)0xfca85454, (unsigned int)0xd66dbbbb,
    (unsigned int)0x3a2c1616,
};
static const uint32_t Te2[256] = {
    (unsigned int)0x63a5c663, (unsigned int)0x7c84f87c, (unsigned int)0x7799ee77, (unsigned int)0x7b8df67b, (unsigned int)0xf20dfff2,
    (unsigned int)0x6bbdd66b, (unsigned int)0x6fb1de6f, (unsigned int)0xc55491c5, (unsigned int)0x30506030, (unsigned int)0x01030201,
    (unsigned int)0x67a9ce67, (unsigned int)0x2b7d562b, (unsigned int)0xfe19e7fe, (unsigned int)0xd762b5d7, (unsigned int)0xabe64dab,
    (unsigned int)0x769aec76, (unsigned int)0xca458fca, (unsigned int)0x829d1f82, (unsigned int)0xc94089c9, (unsigned int)0x7d87fa7d,
    (unsigned int)0xfa15effa, (unsigned int)0x59ebb259, (unsigned int)0x47c98e47, (unsigned int)0xf00bfbf0, (unsigned int)0xadec41ad,
    (unsigned int)0xd467b3d4, (unsigned int)0xa2fd5fa2, (unsigned int)0xafea45af, (unsigned int)0x9cbf239c, (unsigned int)0xa4f753a4,
    (unsigned int)0x7296e472, (unsigned int)0xc05b9bc0, (unsigned int)0xb7c275b7, (unsigned int)0xfd1ce1fd, (unsigned int)0x93ae3d93,
    (unsigned int)0x266a4c26, (unsigned int)0x365a6c36, (unsigned int)0x3f417e3f, (unsigned int)0xf702f5f7, (unsigned int)0xcc4f83cc,
    (unsigned int)0x345c6834, (unsigned int)0xa5f451a5, (unsigned int)0xe534d1e5, (unsigned int)0xf108f9f1, (unsigned int)0x7193e271,
    (unsigned int)0xd873abd8, (unsigned int)0x31536231, (unsigned int)0x153f2a15, (unsigned int)0x040c0804, (unsigned int)0xc75295c7,
    (unsigned int)0x23654623, (unsigned int)0xc35e9dc3, (unsigned int)0x18283018, (unsigned int)0x96a13796, (unsigned int)0x050f0a05,
    (unsigned int)0x9ab52f9a, (unsigned int)0x07090e07, (unsigned int)0x12362412, (unsigned int)0x809b1b80, (unsigned int)0xe23ddfe2,
    (unsigned int)0xeb26cdeb, (unsigned int)0x27694e27, (unsigned int)0xb2cd7fb2, (unsigned int)0x759fea75, (unsigned int)0x091b1209,
    (unsigned int)0x839e1d83, (unsigned int)0x2c74582c, (unsigned int)0x1a2e341a, (unsigned int)0x1b2d361b, (unsigned int)0x6eb2dc6e,
    (unsigned int)0x5aeeb45a, (unsigned int)0xa0fb5ba0, (unsigned int)0x52f6a452, (unsigned int)0x3b4d763b, (unsigned int)0xd661b7d6,
    (unsigned int)0xb3ce7db3, (unsigned int)0x297b5229, (unsigned int)0xe33edde3, (unsigned int)0x2f715e2f, (unsigned int)0x84971384,
    (unsigned int)0x53f5a653, (unsigned int)0xd168b9d1, (unsigned int)0x00000000, (unsigned int)0xed2cc1ed, (unsigned int)0x20604020,
    (unsigned int)0xfc1fe3fc, (unsigned int)0xb1c879b1, (unsigned int)0x5bedb65b, (unsigned int)0x6abed46a, (unsigned int)0xcb468dcb,
    (unsigned int)0xbed967be, (unsigned int)0x394b7239, (unsigned int)0x4ade944a, (unsigned int)0x4cd4984c, (unsigned int)0x58e8b058,
    (unsigned int)0xcf4a85cf, (unsigned int)0xd06bbbd0, (unsigned int)0xef2ac5ef, (unsigned int)0xaae54faa, (unsigned int)0xfb16edfb,
    (unsigned int)0x43c58643, (unsigned int)0x4dd79a4d, (unsigned int)0x33556633, (unsigned int)0x85941185, (unsigned int)0x45cf8a45,
    (unsigned int)0xf910e9f9, (unsigned int)0x02060402, (unsigned int)0x7f81fe7f, (unsigned int)0x50f0a050, (unsigned int)0x3c44783c,
    (unsigned int)0x9fba259f, (unsigned int)0xa8e34ba8, (unsigned int)0x51f3a251, (unsigned int)0xa3fe5da3, (unsigned int)0x40c08040,
    (unsigned int)0x8f8a058f, (unsigned int)0x92ad3f92, (unsigned int)0x9dbc219d, (unsigned int)0x38487038, (unsigned int)0xf504f1f5,
    (unsigned int)0xbcdf63bc, (unsigned int)0xb6c177b6, (unsigned int)0xda75afda, (unsigned int)0x21634221, (unsigned int)0x10302010,
    (unsigned int)0xff1ae5ff, (unsigned int)0xf30efdf3, (unsigned int)0xd26dbfd2, (unsigned int)0xcd4c81cd, (unsigned int)0x0c14180c,
    (unsigned int)0x13352613, (unsigned int)0xec2fc3ec, (unsigned int)0x5fe1be5f, (unsigned int)0x97a23597, (unsigned int)0x44cc8844,
    (unsigned int)0x17392e17, (unsigned int)0xc45793c4, (unsigned int)0xa7f255a7, (unsigned int)0x7e82fc7e, (unsigned int)0x3d477a3d,
    (unsigned int)0x64acc864, (unsigned int)0x5de7ba5d, (unsigned int)0x192b3219, (unsigned int)0x7395e673, (unsigned int)0x60a0c060,
    (unsigned int)0x81981981, (unsigned int)0x4fd19e4f, (unsigned int)0xdc7fa3dc, (unsigned int)0x22664422, (unsigned int)0x2a7e542a,
    (unsigned int)0x90ab3b90, (unsigned int)0x88830b88, (unsigned int)0x46ca8c46, (unsigned int)0xee29c7ee, (unsigned int)0xb8d36bb8,
    (unsigned int)0x143c2814, (unsigned int)0xde79a7de, (unsigned int)0x5ee2bc5e, (unsigned int)0x0b1d160b, (unsigned int)0xdb76addb,
    (unsigned int)0xe03bdbe0, (unsigned int)0x32566432, (unsigned int)0x3a4e743a, (unsigned int)0x0a1e140a, (unsigned int)0x49db9249,
    (unsigned int)0x060a0c06, (unsigned int)0x246c4824, (unsigned int)0x5ce4b85c, (unsigned int)0xc25d9fc2, (unsigned int)0xd36ebdd3,
    (unsigned int)0xacef43ac, (unsigned int)0x62a6c462, (unsigned int)0x91a83991, (unsigned int)0x95a43195, (unsigned int)0xe437d3e4,
    (unsigned int)0x798bf279, (unsigned int)0xe732d5e7, (unsigned int)0xc8438bc8, (unsigned int)0x37596e37, (unsigned int)0x6db7da6d,
    (unsigned int)0x8d8c018d, (unsigned int)0xd564b1d5, (unsigned int)0x4ed29c4e, (unsigned int)0xa9e049a9, (unsigned int)0x6cb4d86c,
    (unsigned int)0x56faac56, (unsigned int)0xf407f3f4, (unsigned int)0xea25cfea, (unsigned int)0x65afca65, (unsigned int)0x7a8ef47a,
    (unsigned int)0xaee947ae, (unsigned int)0x08181008, (unsigned int)0xbad56fba, (unsigned int)0x7888f078, (unsigned int)0x256f4a25,
    (unsigned int)0x2e725c2e, (unsigned int)0x1c24381c, (unsigned int)0xa6f157a6, (unsigned int)0xb4c773b4, (unsigned int)0xc65197c6,
    (unsigned int)0xe823cbe8, (unsigned int)0xdd7ca1dd, (unsigned int)0x749ce874, (unsigned int)0x1f213e1f, (unsigned int)0x4bdd964b,
    (unsigned int)0xbddc61bd, (unsigned int)0x8b860d8b, (unsigned int)0x8a850f8a, (unsigned int)0x7090e070, (unsigned int)0x3e427c3e,
    (unsigned int)0xb5c471b5, (unsigned int)0x66aacc66, (unsigned int)0x48d89048, (unsigned int)0x03050603, (unsigned int)0xf601f7f6,
    (unsigned int)0x0e121c0e, (unsigned int)0x61a3c261, (unsigned int)0x355f6a35, (unsigned int)0x57f9ae57, (unsigned int)0xb9d069b9,
    (unsigned int)0x86911786, (unsigned int)0xc15899c1, (unsigned int)0x1d273a1d, (unsigned int)0x9eb9279e, (unsigned int)0xe138d9e1,
    (unsigned int)0xf813ebf8, (unsigned int)0x98b32b98, (unsigned int)0x11332211, (unsigned int)0x69bbd269, (unsigned int)0xd970a9d9,
    (unsigned int)0x8e89078e, (unsigned int)0x94a73394, (unsigned int)0x9bb62d9b, (unsigned int)0x1e223c1e, (unsigned int)0x87921587,
    (unsigned int)0xe920c9e9, (unsigned int)0xce4987ce, (unsigned int)0x55ffaa55, (unsigned int)0x28785028, (unsigned int)0xdf7aa5df,
    (unsigned int)0x8c8f038c, (unsigned int)0xa1f859a1, (unsigned int)0x89800989, (unsigned int)0x0d171a0d, (unsigned int)0xbfda65bf,
    (unsigned int)0xe631d7e6, (unsigned int)0x42c68442, (unsigned int)0x68b8d068, (unsigned int)0x41c38241, (unsigned int)0x99b02999,
    (unsigned int)0x2d775a2d, (unsigned int)0x0f111e0f, (unsigned int)0xb0cb7bb0, (unsigned int)0x54fca854, (unsigned int)0xbbd66dbb,
    (unsigned int)0x163a2c16,
};
static const uint32_t Te3[256] = {

    (unsigned int)0x6363a5c6, (unsigned int)0x7c7c84f8, (unsigned int)0x777799ee, (unsigned int)0x7b7b8df6, (unsigned int)0xf2f20dff,
    (unsigned int)0x6b6bbdd6, (unsigned int)0x6f6fb1de, (unsigned int)0xc5c55491, (unsigned int)0x30305060, (unsigned int)0x01010302,
    (unsigned int)0x6767a9ce, (unsigned int)0x2b2b7d56, (unsigned int)0xfefe19e7, (unsigned int)0xd7d762b5, (unsigned int)0xababe64d,
    (unsigned int)0x76769aec, (unsigned int)0xcaca458f, (unsigned int)0x82829d1f, (unsigned int)0xc9c94089, (unsigned int)0x7d7d87fa,
    (unsigned int)0xfafa15ef, (unsigned int)0x5959ebb2, (unsigned int)0x4747c98e, (unsigned int)0xf0f00bfb, (unsigned int)0xadadec41,
    (unsigned int)0xd4d467b3, (unsigned int)0xa2a2fd5f, (unsigned int)0xafafea45, (unsigned int)0x9c9cbf23, (unsigned int)0xa4a4f753,
    (unsigned int)0x727296e4, (unsigned int)0xc0c05b9b, (unsigned int)0xb7b7c275, (unsigned int)0xfdfd1ce1, (unsigned int)0x9393ae3d,
    (unsigned int)0x26266a4c, (unsigned int)0x36365a6c, (unsigned int)0x3f3f417e, (unsigned int)0xf7f702f5, (unsigned int)0xcccc4f83,
    (unsigned int)0x34345c68, (unsigned int)0xa5a5f451, (unsigned int)0xe5e534d1, (unsigned int)0xf1f108f9, (unsigned int)0x717193e2,
    (unsigned int)0xd8d873ab, (unsigned int)0x31315362, (unsigned int)0x15153f2a, (unsigned int)0x04040c08, (unsigned int)0xc7c75295,
    (unsigned int)0x23236546, (unsigned int)0xc3c35e9d, (unsigned int)0x18182830, (unsigned int)0x9696a137, (unsigned int)0x05050f0a,
    (unsigned int)0x9a9ab52f, (unsigned int)0x0707090e, (unsigned int)0x12123624, (unsigned int)0x80809b1b, (unsigned int)0xe2e23ddf,
    (unsigned int)0xebeb26cd, (unsigned int)0x2727694e, (unsigned int)0xb2b2cd7f, (unsigned int)0x75759fea, (unsigned int)0x09091b12,
    (unsigned int)0x83839e1d, (unsigned int)0x2c2c7458, (unsigned int)0x1a1a2e34, (unsigned int)0x1b1b2d36, (unsigned int)0x6e6eb2dc,
    (unsigned int)0x5a5aeeb4, (unsigned int)0xa0a0fb5b, (unsigned int)0x5252f6a4, (unsigned int)0x3b3b4d76, (unsigned int)0xd6d661b7,
    (unsigned int)0xb3b3ce7d, (unsigned int)0x29297b52, (unsigned int)0xe3e33edd, (unsigned int)0x2f2f715e, (unsigned int)0x84849713,
    (unsigned int)0x5353f5a6, (unsigned int)0xd1d168b9, (unsigned int)0x00000000, (unsigned int)0xeded2cc1, (unsigned int)0x20206040,
    (unsigned int)0xfcfc1fe3, (unsigned int)0xb1b1c879, (unsigned int)0x5b5bedb6, (unsigned int)0x6a6abed4, (unsigned int)0xcbcb468d,
    (unsigned int)0xbebed967, (unsigned int)0x39394b72, (unsigned int)0x4a4ade94, (unsigned int)0x4c4cd498, (unsigned int)0x5858e8b0,
    (unsigned int)0xcfcf4a85, (unsigned int)0xd0d06bbb, (unsigned int)0xefef2ac5, (unsigned int)0xaaaae54f, (unsigned int)0xfbfb16ed,
    (unsigned int)0x4343c586, (unsigned int)0x4d4dd79a, (unsigned int)0x33335566, (unsigned int)0x85859411, (unsigned int)0x4545cf8a,
    (unsigned int)0xf9f910e9, (unsigned int)0x02020604, (unsigned int)0x7f7f81fe, (unsigned int)0x5050f0a0, (unsigned int)0x3c3c4478,
    (unsigned int)0x9f9fba25, (unsigned int)0xa8a8e34b, (unsigned int)0x5151f3a2, (unsigned int)0xa3a3fe5d, (unsigned int)0x4040c080,
    (unsigned int)0x8f8f8a05, (unsigned int)0x9292ad3f, (unsigned int)0x9d9dbc21, (unsigned int)0x38384870, (unsigned int)0xf5f504f1,
    (unsigned int)0xbcbcdf63, (unsigned int)0xb6b6c177, (unsigned int)0xdada75af, (unsigned int)0x21216342, (unsigned int)0x10103020,
    (unsigned int)0xffff1ae5, (unsigned int)0xf3f30efd, (unsigned int)0xd2d26dbf, (unsigned int)0xcdcd4c81, (unsigned int)0x0c0c1418,
    (unsigned int)0x13133526, (unsigned int)0xecec2fc3, (unsigned int)0x5f5fe1be, (unsigned int)0x9797a235, (unsigned int)0x4444cc88,
    (unsigned int)0x1717392e, (unsigned int)0xc4c45793, (unsigned int)0xa7a7f255, (unsigned int)0x7e7e82fc, (unsigned int)0x3d3d477a,
    (unsigned int)0x6464acc8, (unsigned int)0x5d5de7ba, (unsigned int)0x19192b32, (unsigned int)0x737395e6, (unsigned int)0x6060a0c0,
    (unsigned int)0x81819819, (unsigned int)0x4f4fd19e, (unsigned int)0xdcdc7fa3, (unsigned int)0x22226644, (unsigned int)0x2a2a7e54,
    (unsigned int)0x9090ab3b, (unsigned int)0x8888830b, (unsigned int)0x4646ca8c, (unsigned int)0xeeee29c7, (unsigned int)0xb8b8d36b,
    (unsigned int)0x14143c28, (unsigned int)0xdede79a7, (unsigned int)0x5e5ee2bc, (unsigned int)0x0b0b1d16, (unsigned int)0xdbdb76ad,
    (unsigned int)0xe0e03bdb, (unsigned int)0x32325664, (unsigned int)0x3a3a4e74, (unsigned int)0x0a0a1e14, (unsigned int)0x4949db92,
    (unsigned int)0x06060a0c, (unsigned int)0x24246c48, (unsigned int)0x5c5ce4b8, (unsigned int)0xc2c25d9f, (unsigned int)0xd3d36ebd,
    (unsigned int)0xacacef43, (unsigned int)0x6262a6c4, (unsigned int)0x9191a839, (unsigned int)0x9595a431, (unsigned int)0xe4e437d3,
    (unsigned int)0x79798bf2, (unsigned int)0xe7e732d5, (unsigned int)0xc8c8438b, (unsigned int)0x3737596e, (unsigned int)0x6d6db7da,
    (unsigned int)0x8d8d8c01, (unsigned int)0xd5d564b1, (unsigned int)0x4e4ed29c, (unsigned int)0xa9a9e049, (unsigned int)0x6c6cb4d8,
    (unsigned int)0x5656faac, (unsigned int)0xf4f407f3, (unsigned int)0xeaea25cf, (unsigned int)0x6565afca, (unsigned int)0x7a7a8ef4,
    (unsigned int)0xaeaee947, (unsigned int)0x08081810, (unsigned int)0xbabad56f, (unsigned int)0x787888f0, (unsigned int)0x25256f4a,
    (unsigned int)0x2e2e725c, (unsigned int)0x1c1c2438, (unsigned int)0xa6a6f157, (unsigned int)0xb4b4c773, (unsigned int)0xc6c65197,
    (unsigned int)0xe8e823cb, (unsigned int)0xdddd7ca1, (unsigned int)0x74749ce8, (unsigned int)0x1f1f213e, (unsigned int)0x4b4bdd96,
    (unsigned int)0xbdbddc61, (unsigned int)0x8b8b860d, (unsigned int)0x8a8a850f, (unsigned int)0x707090e0, (unsigned int)0x3e3e427c,
    (unsigned int)0xb5b5c471, (unsigned int)0x6666aacc, (unsigned int)0x4848d890, (unsigned int)0x03030506, (unsigned int)0xf6f601f7,
    (unsigned int)0x0e0e121c, (unsigned int)0x6161a3c2, (unsigned int)0x35355f6a, (unsigned int)0x5757f9ae, (unsigned int)0xb9b9d069,
    (unsigned int)0x86869117, (unsigned int)0xc1c15899, (unsigned int)0x1d1d273a, (unsigned int)0x9e9eb927, (unsigned int)0xe1e138d9,
    (unsigned int)0xf8f813eb, (unsigned int)0x9898b32b, (unsigned int)0x11113322, (unsigned int)0x6969bbd2, (unsigned int)0xd9d970a9,
    (unsigned int)0x8e8e8907, (unsigned int)0x9494a733, (unsigned int)0x9b9bb62d, (unsigned int)0x1e1e223c, (unsigned int)0x87879215,
    (unsigned int)0xe9e920c9, (unsigned int)0xcece4987, (unsigned int)0x5555ffaa, (unsigned int)0x28287850, (unsigned int)0xdfdf7aa5,
    (unsigned int)0x8c8c8f03, (unsigned int)0xa1a1f859, (unsigned int)0x89898009, (unsigned int)0x0d0d171a, (unsigned int)0xbfbfda65,
    (unsigned int)0xe6e631d7, (unsigned int)0x4242c684, (unsigned int)0x6868b8d0, (unsigned int)0x4141c382, (unsigned int)0x9999b029,
    (unsigned int)0x2d2d775a, (unsigned int)0x0f0f111e, (unsigned int)0xb0b0cb7b, (unsigned int)0x5454fca8, (unsigned int)0xbbbbd66d,
    (unsigned int)0x16163a2c,
};
static const uint32_t Te4[256] = {
    (unsigned int)0x63636363, (unsigned int)0x7c7c7c7c, (unsigned int)0x77777777, (unsigned int)0x7b7b7b7b, (unsigned int)0xf2f2f2f2,
    (unsigned int)0x6b6b6b6b, (unsigned int)0x6f6f6f6f, (unsigned int)0xc5c5c5c5, (unsigned int)0x30303030, (unsigned int)0x01010101,
    (unsigned int)0x67676767, (unsigned int)0x2b2b2b2b, (unsigned int)0xfefefefe, (unsigned int)0xd7d7d7d7, (unsigned int)0xabababab,
    (unsigned int)0x76767676, (unsigned int)0xcacacaca, (unsigned int)0x82828282, (unsigned int)0xc9c9c9c9, (unsigned int)0x7d7d7d7d,
    (unsigned int)0xfafafafa, (unsigned int)0x59595959, (unsigned int)0x47474747, (unsigned int)0xf0f0f0f0, (unsigned int)0xadadadad,
    (unsigned int)0xd4d4d4d4, (unsigned int)0xa2a2a2a2, (unsigned int)0xafafafaf, (unsigned int)0x9c9c9c9c, (unsigned int)0xa4a4a4a4,
    (unsigned int)0x72727272, (unsigned int)0xc0c0c0c0, (unsigned int)0xb7b7b7b7, (unsigned int)0xfdfdfdfd, (unsigned int)0x93939393,
    (unsigned int)0x26262626, (unsigned int)0x36363636, (unsigned int)0x3f3f3f3f, (unsigned int)0xf7f7f7f7, (unsigned int)0xcccccccc,
    (unsigned int)0x34343434, (unsigned int)0xa5a5a5a5, (unsigned int)0xe5e5e5e5, (unsigned int)0xf1f1f1f1, (unsigned int)0x71717171,
    (unsigned int)0xd8d8d8d8, (unsigned int)0x31313131, (unsigned int)0x15151515, (unsigned int)0x04040404, (unsigned int)0xc7c7c7c7,
    (unsigned int)0x23232323, (unsigned int)0xc3c3c3c3, (unsigned int)0x18181818, (unsigned int)0x96969696, (unsigned int)0x05050505,
    (unsigned int)0x9a9a9a9a, (unsigned int)0x07070707, (unsigned int)0x12121212, (unsigned int)0x80808080, (unsigned int)0xe2e2e2e2,
    (unsigned int)0xebebebeb, (unsigned int)0x27272727, (unsigned int)0xb2b2b2b2, (unsigned int)0x75757575, (unsigned int)0x09090909,
    (unsigned int)0x83838383, (unsigned int)0x2c2c2c2c, (unsigned int)0x1a1a1a1a, (unsigned int)0x1b1b1b1b, (unsigned int)0x6e6e6e6e,
    (unsigned int)0x5a5a5a5a, (unsigned int)0xa0a0a0a0, (unsigned int)0x52525252, (unsigned int)0x3b3b3b3b, (unsigned int)0xd6d6d6d6,
    (unsigned int)0xb3b3b3b3, (unsigned int)0x29292929, (unsigned int)0xe3e3e3e3, (unsigned int)0x2f2f2f2f, (unsigned int)0x84848484,
    (unsigned int)0x53535353, (unsigned int)0xd1d1d1d1, (unsigned int)0x00000000, (unsigned int)0xedededed, (unsigned int)0x20202020,
    (unsigned int)0xfcfcfcfc, (unsigned int)0xb1b1b1b1, (unsigned int)0x5b5b5b5b, (unsigned int)0x6a6a6a6a, (unsigned int)0xcbcbcbcb,
    (unsigned int)0xbebebebe, (unsigned int)0x39393939, (unsigned int)0x4a4a4a4a, (unsigned int)0x4c4c4c4c, (unsigned int)0x58585858,
    (unsigned int)0xcfcfcfcf, (unsigned int)0xd0d0d0d0, (unsigned int)0xefefefef, (unsigned int)0xaaaaaaaa, (unsigned int)0xfbfbfbfb,
    (unsigned int)0x43434343, (unsigned int)0x4d4d4d4d, (unsigned int)0x33333333, (unsigned int)0x85858585, (unsigned int)0x45454545,
    (unsigned int)0xf9f9f9f9, (unsigned int)0x02020202, (unsigned int)0x7f7f7f7f, (unsigned int)0x50505050, (unsigned int)0x3c3c3c3c,
    (unsigned int)0x9f9f9f9f, (unsigned int)0xa8a8a8a8, (unsigned int)0x51515151, (unsigned int)0xa3a3a3a3, (unsigned int)0x40404040,
    (unsigned int)0x8f8f8f8f, (unsigned int)0x92929292, (unsigned int)0x9d9d9d9d, (unsigned int)0x38383838, (unsigned int)0xf5f5f5f5,
    (unsigned int)0xbcbcbcbc, (unsigned int)0xb6b6b6b6, (unsigned int)0xdadadada, (unsigned int)0x21212121, (unsigned int)0x10101010,
    (unsigned int)0xffffffff, (unsigned int)0xf3f3f3f3, (unsigned int)0xd2d2d2d2, (unsigned int)0xcdcdcdcd, (unsigned int)0x0c0c0c0c,
    (unsigned int)0x13131313, (unsigned int)0xecececec, (unsigned int)0x5f5f5f5f, (unsigned int)0x97979797, (unsigned int)0x44444444,
    (unsigned int)0x17171717, (unsigned int)0xc4c4c4c4, (unsigned int)0xa7a7a7a7, (unsigned int)0x7e7e7e7e, (unsigned int)0x3d3d3d3d,
    (unsigned int)0x64646464, (unsigned int)0x5d5d5d5d, (unsigned int)0x19191919, (unsigned int)0x73737373, (unsigned int)0x60606060,
    (unsigned int)0x81818181, (unsigned int)0x4f4f4f4f, (unsigned int)0xdcdcdcdc, (unsigned int)0x22222222, (unsigned int)0x2a2a2a2a,
    (unsigned int)0x90909090, (unsigned int)0x88888888, (unsigned int)0x46464646, (unsigned int)0xeeeeeeee, (unsigned int)0xb8b8b8b8,
    (unsigned int)0x14141414, (unsigned int)0xdededede, (unsigned int)0x5e5e5e5e, (unsigned int)0x0b0b0b0b, (unsigned int)0xdbdbdbdb,
    (unsigned int)0xe0e0e0e0, (unsigned int)0x32323232, (unsigned int)0x3a3a3a3a, (unsigned int)0x0a0a0a0a, (unsigned int)0x49494949,
    (unsigned int)0x06060606, (unsigned int)0x24242424, (unsigned int)0x5c5c5c5c, (unsigned int)0xc2c2c2c2, (unsigned int)0xd3d3d3d3,
    (unsigned int)0xacacacac, (unsigned int)0x62626262, (unsigned int)0x91919191, (unsigned int)0x95959595, (unsigned int)0xe4e4e4e4,
    (unsigned int)0x79797979, (unsigned int)0xe7e7e7e7, (unsigned int)0xc8c8c8c8, (unsigned int)0x37373737, (unsigned int)0x6d6d6d6d,
    (unsigned int)0x8d8d8d8d, (unsigned int)0xd5d5d5d5, (unsigned int)0x4e4e4e4e, (unsigned int)0xa9a9a9a9, (unsigned int)0x6c6c6c6c,
    (unsigned int)0x56565656, (unsigned int)0xf4f4f4f4, (unsigned int)0xeaeaeaea, (unsigned int)0x65656565, (unsigned int)0x7a7a7a7a,
    (unsigned int)0xaeaeaeae, (unsigned int)0x08080808, (unsigned int)0xbabababa, (unsigned int)0x78787878, (unsigned int)0x25252525,
    (unsigned int)0x2e2e2e2e, (unsigned int)0x1c1c1c1c, (unsigned int)0xa6a6a6a6, (unsigned int)0xb4b4b4b4, (unsigned int)0xc6c6c6c6,
    (unsigned int)0xe8e8e8e8, (unsigned int)0xdddddddd, (unsigned int)0x74747474, (unsigned int)0x1f1f1f1f, (unsigned int)0x4b4b4b4b,
    (unsigned int)0xbdbdbdbd, (unsigned int)0x8b8b8b8b, (unsigned int)0x8a8a8a8a, (unsigned int)0x70707070, (unsigned int)0x3e3e3e3e,
    (unsigned int)0xb5b5b5b5, (unsigned int)0x66666666, (unsigned int)0x48484848, (unsigned int)0x03030303, (unsigned int)0xf6f6f6f6,
    (unsigned int)0x0e0e0e0e, (unsigned int)0x61616161, (unsigned int)0x35353535, (unsigned int)0x57575757, (unsigned int)0xb9b9b9b9,
    (unsigned int)0x86868686, (unsigned int)0xc1c1c1c1, (unsigned int)0x1d1d1d1d, (unsigned int)0x9e9e9e9e, (unsigned int)0xe1e1e1e1,
    (unsigned int)0xf8f8f8f8, (unsigned int)0x98989898, (unsigned int)0x11111111, (unsigned int)0x69696969, (unsigned int)0xd9d9d9d9,
    (unsigned int)0x8e8e8e8e, (unsigned int)0x94949494, (unsigned int)0x9b9b9b9b, (unsigned int)0x1e1e1e1e, (unsigned int)0x87878787,
    (unsigned int)0xe9e9e9e9, (unsigned int)0xcececece, (unsigned int)0x55555555, (unsigned int)0x28282828, (unsigned int)0xdfdfdfdf,
    (unsigned int)0x8c8c8c8c, (unsigned int)0xa1a1a1a1, (unsigned int)0x89898989, (unsigned int)0x0d0d0d0d, (unsigned int)0xbfbfbfbf,
    (unsigned int)0xe6e6e6e6, (unsigned int)0x42424242, (unsigned int)0x68686868, (unsigned int)0x41414141, (unsigned int)0x99999999,
    (unsigned int)0x2d2d2d2d, (unsigned int)0x0f0f0f0f, (unsigned int)0xb0b0b0b0, (unsigned int)0x54545454, (unsigned int)0xbbbbbbbb,
    (unsigned int)0x16161616,
};
static const uint32_t Td0[256] = {
    (unsigned int)0x51f4a750, (unsigned int)0x7e416553, (unsigned int)0x1a17a4c3, (unsigned int)0x3a275e96, (unsigned int)0x3bab6bcb,
    (unsigned int)0x1f9d45f1, (unsigned int)0xacfa58ab, (unsigned int)0x4be30393, (unsigned int)0x2030fa55, (unsigned int)0xad766df6,
    (unsigned int)0x88cc7691, (unsigned int)0xf5024c25, (unsigned int)0x4fe5d7fc, (unsigned int)0xc52acbd7, (unsigned int)0x26354480,
    (unsigned int)0xb562a38f, (unsigned int)0xdeb15a49, (unsigned int)0x25ba1b67, (unsigned int)0x45ea0e98, (unsigned int)0x5dfec0e1,
    (unsigned int)0xc32f7502, (unsigned int)0x814cf012, (unsigned int)0x8d4697a3, (unsigned int)0x6bd3f9c6, (unsigned int)0x038f5fe7,
    (unsigned int)0x15929c95, (unsigned int)0xbf6d7aeb, (unsigned int)0x955259da, (unsigned int)0xd4be832d, (unsigned int)0x587421d3,
    (unsigned int)0x49e06929, (unsigned int)0x8ec9c844, (unsigned int)0x75c2896a, (unsigned int)0xf48e7978, (unsigned int)0x99583e6b,
    (unsigned int)0x27b971dd, (unsigned int)0xbee14fb6, (unsigned int)0xf088ad17, (unsigned int)0xc920ac66, (unsigned int)0x7dce3ab4,
    (unsigned int)0x63df4a18, (unsigned int)0xe51a3182, (unsigned int)0x97513360, (unsigned int)0x62537f45, (unsigned int)0xb16477e0,
    (unsigned int)0xbb6bae84, (unsigned int)0xfe81a01c, (unsigned int)0xf9082b94, (unsigned int)0x70486858, (unsigned int)0x8f45fd19,
    (unsigned int)0x94de6c87, (unsigned int)0x527bf8b7, (unsigned int)0xab73d323, (unsigned int)0x724b02e2, (unsigned int)0xe31f8f57,
    (unsigned int)0x6655ab2a, (unsigned int)0xb2eb2807, (unsigned int)0x2fb5c203, (unsigned int)0x86c57b9a, (unsigned int)0xd33708a5,
    (unsigned int)0x302887f2, (unsigned int)0x23bfa5b2, (unsigned int)0x02036aba, (unsigned int)0xed16825c, (unsigned int)0x8acf1c2b,
    (unsigned int)0xa779b492, (unsigned int)0xf307f2f0, (unsigned int)0x4e69e2a1, (unsigned int)0x65daf4cd, (unsigned int)0x0605bed5,
    (unsigned int)0xd134621f, (unsigned int)0xc4a6fe8a, (unsigned int)0x342e539d, (unsigned int)0xa2f355a0, (unsigned int)0x058ae132,
    (unsigned int)0xa4f6eb75, (unsigned int)0x0b83ec39, (unsigned int)0x4060efaa, (unsigned int)0x5e719f06, (unsigned int)0xbd6e1051,
    (unsigned int)0x3e218af9, (unsigned int)0x96dd063d, (unsigned int)0xdd3e05ae, (unsigned int)0x4de6bd46, (unsigned int)0x91548db5,
    (unsigned int)0x71c45d05, (unsigned int)0x0406d46f, (unsigned int)0x605015ff, (unsigned int)0x1998fb24, (unsigned int)0xd6bde997,
    (unsigned int)0x894043cc, (unsigned int)0x67d99e77, (unsigned int)0xb0e842bd, (unsigned int)0x07898b88, (unsigned int)0xe7195b38,
    (unsigned int)0x79c8eedb, (unsigned int)0xa17c0a47, (unsigned int)0x7c420fe9, (unsigned int)0xf8841ec9, (unsigned int)0x00000000,
    (unsigned int)0x09808683, (unsigned int)0x322bed48, (unsigned int)0x1e1170ac, (unsigned int)0x6c5a724e, (unsigned int)0xfd0efffb,
    (unsigned int)0x0f853856, (unsigned int)0x3daed51e, (unsigned int)0x362d3927, (unsigned int)0x0a0fd964, (unsigned int)0x685ca621,
    (unsigned int)0x9b5b54d1, (unsigned int)0x24362e3a, (unsigned int)0x0c0a67b1, (unsigned int)0x9357e70f, (unsigned int)0xb4ee96d2,
    (unsigned int)0x1b9b919e, (unsigned int)0x80c0c54f, (unsigned int)0x61dc20a2, (unsigned int)0x5a774b69, (unsigned int)0x1c121a16,
    (unsigned int)0xe293ba0a, (unsigned int)0xc0a02ae5, (unsigned int)0x3c22e043, (unsigned int)0x121b171d, (unsigned int)0x0e090d0b,
    (unsigned int)0xf28bc7ad, (unsigned int)0x2db6a8b9, (unsigned int)0x141ea9c8, (unsigned int)0x57f11985, (unsigned int)0xaf75074c,
    (unsigned int)0xee99ddbb, (unsigned int)0xa37f60fd, (unsigned int)0xf701269f, (unsigned int)0x5c72f5bc, (unsigned int)0x44663bc5,
    (unsigned int)0x5bfb7e34, (unsigned int)0x8b432976, (unsigned int)0xcb23c6dc, (unsigned int)0xb6edfc68, (unsigned int)0xb8e4f163,
    (unsigned int)0xd731dcca, (unsigned int)0x42638510, (unsigned int)0x13972240, (unsigned int)0x84c61120, (unsigned int)0x854a247d,
    (unsigned int)0xd2bb3df8, (unsigned int)0xaef93211, (unsigned int)0xc729a16d, (unsigned int)0x1d9e2f4b, (unsigned int)0xdcb230f3,
    (unsigned int)0x0d8652ec, (unsigned int)0x77c1e3d0, (unsigned int)0x2bb3166c, (unsigned int)0xa970b999, (unsigned int)0x119448fa,
    (unsigned int)0x47e96422, (unsigned int)0xa8fc8cc4, (unsigned int)0xa0f03f1a, (unsigned int)0x567d2cd8, (unsigned int)0x223390ef,
    (unsigned int)0x87494ec7, (unsigned int)0xd938d1c1, (unsigned int)0x8ccaa2fe, (unsigned int)0x98d40b36, (unsigned int)0xa6f581cf,
    (unsigned int)0xa57ade28, (unsigned int)0xdab78e26, (unsigned int)0x3fadbfa4, (unsigned int)0x2c3a9de4, (unsigned int)0x5078920d,
    (unsigned int)0x6a5fcc9b, (unsigned int)0x547e4662, (unsigned int)0xf68d13c2, (unsigned int)0x90d8b8e8, (unsigned int)0x2e39f75e,
    (unsigned int)0x82c3aff5, (unsigned int)0x9f5d80be, (unsigned int)0x69d0937c, (unsigned int)0x6fd52da9, (unsigned int)0xcf2512b3,
    (unsigned int)0xc8ac993b, (unsigned int)0x10187da7, (unsigned int)0xe89c636e, (unsigned int)0xdb3bbb7b, (unsigned int)0xcd267809,
    (unsigned int)0x6e5918f4, (unsigned int)0xec9ab701, (unsigned int)0x834f9aa8, (unsigned int)0xe6956e65, (unsigned int)0xaaffe67e,
    (unsigned int)0x21bccf08, (unsigned int)0xef15e8e6, (unsigned int)0xbae79bd9, (unsigned int)0x4a6f36ce, (unsigned int)0xea9f09d4,
    (unsigned int)0x29b07cd6, (unsigned int)0x31a4b2af, (unsigned int)0x2a3f2331, (unsigned int)0xc6a59430, (unsigned int)0x35a266c0,
    (unsigned int)0x744ebc37, (unsigned int)0xfc82caa6, (unsigned int)0xe090d0b0, (unsigned int)0x33a7d815, (unsigned int)0xf104984a,
    (unsigned int)0x41ecdaf7, (unsigned int)0x7fcd500e, (unsigned int)0x1791f62f, (unsigned int)0x764dd68d, (unsigned int)0x43efb04d,
    (unsigned int)0xccaa4d54, (unsigned int)0xe49604df, (unsigned int)0x9ed1b5e3, (unsigned int)0x4c6a881b, (unsigned int)0xc12c1fb8,
    (unsigned int)0x4665517f, (unsigned int)0x9d5eea04, (unsigned int)0x018c355d, (unsigned int)0xfa877473, (unsigned int)0xfb0b412e,
    (unsigned int)0xb3671d5a, (unsigned int)0x92dbd252, (unsigned int)0xe9105633, (unsigned int)0x6dd64713, (unsigned int)0x9ad7618c,
    (unsigned int)0x37a10c7a, (unsigned int)0x59f8148e, (unsigned int)0xeb133c89, (unsigned int)0xcea927ee, (unsigned int)0xb761c935,
    (unsigned int)0xe11ce5ed, (unsigned int)0x7a47b13c, (unsigned int)0x9cd2df59, (unsigned int)0x55f2733f, (unsigned int)0x1814ce79,
    (unsigned int)0x73c737bf, (unsigned int)0x53f7cdea, (unsigned int)0x5ffdaa5b, (unsigned int)0xdf3d6f14, (unsigned int)0x7844db86,
    (unsigned int)0xcaaff381, (unsigned int)0xb968c43e, (unsigned int)0x3824342c, (unsigned int)0xc2a3405f, (unsigned int)0x161dc372,
    (unsigned int)0xbce2250c, (unsigned int)0x283c498b, (unsigned int)0xff0d9541, (unsigned int)0x39a80171, (unsigned int)0x080cb3de,
    (unsigned int)0xd8b4e49c, (unsigned int)0x6456c190, (unsigned int)0x7bcb8461, (unsigned int)0xd532b670, (unsigned int)0x486c5c74,
    (unsigned int)0xd0b85742,
};
static const uint32_t Td1[256] = {
    (unsigned int)0x5051f4a7, (unsigned int)0x537e4165, (unsigned int)0xc31a17a4, (unsigned int)0x963a275e, (unsigned int)0xcb3bab6b,
    (unsigned int)0xf11f9d45, (unsigned int)0xabacfa58, (unsigned int)0x934be303, (unsigned int)0x552030fa, (unsigned int)0xf6ad766d,
    (unsigned int)0x9188cc76, (unsigned int)0x25f5024c, (unsigned int)0xfc4fe5d7, (unsigned int)0xd7c52acb, (unsigned int)0x80263544,
    (unsigned int)0x8fb562a3, (unsigned int)0x49deb15a, (unsigned int)0x6725ba1b, (unsigned int)0x9845ea0e, (unsigned int)0xe15dfec0,
    (unsigned int)0x02c32f75, (unsigned int)0x12814cf0, (unsigned int)0xa38d4697, (unsigned int)0xc66bd3f9, (unsigned int)0xe7038f5f,
    (unsigned int)0x9515929c, (unsigned int)0xebbf6d7a, (unsigned int)0xda955259, (unsigned int)0x2dd4be83, (unsigned int)0xd3587421,
    (unsigned int)0x2949e069, (unsigned int)0x448ec9c8, (unsigned int)0x6a75c289, (unsigned int)0x78f48e79, (unsigned int)0x6b99583e,
    (unsigned int)0xdd27b971, (unsigned int)0xb6bee14f, (unsigned int)0x17f088ad, (unsigned int)0x66c920ac, (unsigned int)0xb47dce3a,
    (unsigned int)0x1863df4a, (unsigned int)0x82e51a31, (unsigned int)0x60975133, (unsigned int)0x4562537f, (unsigned int)0xe0b16477,
    (unsigned int)0x84bb6bae, (unsigned int)0x1cfe81a0, (unsigned int)0x94f9082b, (unsigned int)0x58704868, (unsigned int)0x198f45fd,
    (unsigned int)0x8794de6c, (unsigned int)0xb7527bf8, (unsigned int)0x23ab73d3, (unsigned int)0xe2724b02, (unsigned int)0x57e31f8f,
    (unsigned int)0x2a6655ab, (unsigned int)0x07b2eb28, (unsigned int)0x032fb5c2, (unsigned int)0x9a86c57b, (unsigned int)0xa5d33708,
    (unsigned int)0xf2302887, (unsigned int)0xb223bfa5, (unsigned int)0xba02036a, (unsigned int)0x5ced1682, (unsigned int)0x2b8acf1c,
    (unsigned int)0x92a779b4, (unsigned int)0xf0f307f2, (unsigned int)0xa14e69e2, (unsigned int)0xcd65daf4, (unsigned int)0xd50605be,
    (unsigned int)0x1fd13462, (unsigned int)0x8ac4a6fe, (unsigned int)0x9d342e53, (unsigned int)0xa0a2f355, (unsigned int)0x32058ae1,
    (unsigned int)0x75a4f6eb, (unsigned int)0x390b83ec, (unsigned int)0xaa4060ef, (unsigned int)0x065e719f, (unsigned int)0x51bd6e10,
    (unsigned int)0xf93e218a, (unsigned int)0x3d96dd06, (unsigned int)0xaedd3e05, (unsigned int)0x464de6bd, (unsigned int)0xb591548d,
    (unsigned int)0x0571c45d, (unsigned int)0x6f0406d4, (unsigned int)0xff605015, (unsigned int)0x241998fb, (unsigned int)0x97d6bde9,
    (unsigned int)0xcc894043, (unsigned int)0x7767d99e, (unsigned int)0xbdb0e842, (unsigned int)0x8807898b, (unsigned int)0x38e7195b,
    (unsigned int)0xdb79c8ee, (unsigned int)0x47a17c0a, (unsigned int)0xe97c420f, (unsigned int)0xc9f8841e, (unsigned int)0x00000000,
    (unsigned int)0x83098086, (unsigned int)0x48322bed, (unsigned int)0xac1e1170, (unsigned int)0x4e6c5a72, (unsigned int)0xfbfd0eff,
    (unsigned int)0x560f8538, (unsigned int)0x1e3daed5, (unsigned int)0x27362d39, (unsigned int)0x640a0fd9, (unsigned int)0x21685ca6,
    (unsigned int)0xd19b5b54, (unsigned int)0x3a24362e, (unsigned int)0xb10c0a67, (unsigned int)0x0f9357e7, (unsigned int)0xd2b4ee96,
    (unsigned int)0x9e1b9b91, (unsigned int)0x4f80c0c5, (unsigned int)0xa261dc20, (unsigned int)0x695a774b, (unsigned int)0x161c121a,
    (unsigned int)0x0ae293ba, (unsigned int)0xe5c0a02a, (unsigned int)0x433c22e0, (unsigned int)0x1d121b17, (unsigned int)0x0b0e090d,
    (unsigned int)0xadf28bc7, (unsigned int)0xb92db6a8, (unsigned int)0xc8141ea9, (unsigned int)0x8557f119, (unsigned int)0x4caf7507,
    (unsigned int)0xbbee99dd, (unsigned int)0xfda37f60, (unsigned int)0x9ff70126, (unsigned int)0xbc5c72f5, (unsigned int)0xc544663b,
    (unsigned int)0x345bfb7e, (unsigned int)0x768b4329, (unsigned int)0xdccb23c6, (unsigned int)0x68b6edfc, (unsigned int)0x63b8e4f1,
    (unsigned int)0xcad731dc, (unsigned int)0x10426385, (unsigned int)0x40139722, (unsigned int)0x2084c611, (unsigned int)0x7d854a24,
    (unsigned int)0xf8d2bb3d, (unsigned int)0x11aef932, (unsigned int)0x6dc729a1, (unsigned int)0x4b1d9e2f, (unsigned int)0xf3dcb230,
    (unsigned int)0xec0d8652, (unsigned int)0xd077c1e3, (unsigned int)0x6c2bb316, (unsigned int)0x99a970b9, (unsigned int)0xfa119448,
    (unsigned int)0x2247e964, (unsigned int)0xc4a8fc8c, (unsigned int)0x1aa0f03f, (unsigned int)0xd8567d2c, (unsigned int)0xef223390,
    (unsigned int)0xc787494e, (unsigned int)0xc1d938d1, (unsigned int)0xfe8ccaa2, (unsigned int)0x3698d40b, (unsigned int)0xcfa6f581,
    (unsigned int)0x28a57ade, (unsigned int)0x26dab78e, (unsigned int)0xa43fadbf, (unsigned int)0xe42c3a9d, (unsigned int)0x0d507892,
    (unsigned int)0x9b6a5fcc, (unsigned int)0x62547e46, (unsigned int)0xc2f68d13, (unsigned int)0xe890d8b8, (unsigned int)0x5e2e39f7,
    (unsigned int)0xf582c3af, (unsigned int)0xbe9f5d80, (unsigned int)0x7c69d093, (unsigned int)0xa96fd52d, (unsigned int)0xb3cf2512,
    (unsigned int)0x3bc8ac99, (unsigned int)0xa710187d, (unsigned int)0x6ee89c63, (unsigned int)0x7bdb3bbb, (unsigned int)0x09cd2678,
    (unsigned int)0xf46e5918, (unsigned int)0x01ec9ab7, (unsigned int)0xa8834f9a, (unsigned int)0x65e6956e, (unsigned int)0x7eaaffe6,
    (unsigned int)0x0821bccf, (unsigned int)0xe6ef15e8, (unsigned int)0xd9bae79b, (unsigned int)0xce4a6f36, (unsigned int)0xd4ea9f09,
    (unsigned int)0xd629b07c, (unsigned int)0xaf31a4b2, (unsigned int)0x312a3f23, (unsigned int)0x30c6a594, (unsigned int)0xc035a266,
    (unsigned int)0x37744ebc, (unsigned int)0xa6fc82ca, (unsigned int)0xb0e090d0, (unsigned int)0x1533a7d8, (unsigned int)0x4af10498,
    (unsigned int)0xf741ecda, (unsigned int)0x0e7fcd50, (unsigned int)0x2f1791f6, (unsigned int)0x8d764dd6, (unsigned int)0x4d43efb0,
    (unsigned int)0x54ccaa4d, (unsigned int)0xdfe49604, (unsigned int)0xe39ed1b5, (unsigned int)0x1b4c6a88, (unsigned int)0xb8c12c1f,
    (unsigned int)0x7f466551, (unsigned int)0x049d5eea, (unsigned int)0x5d018c35, (unsigned int)0x73fa8774, (unsigned int)0x2efb0b41,
    (unsigned int)0x5ab3671d, (unsigned int)0x5292dbd2, (unsigned int)0x33e91056, (unsigned int)0x136dd647, (unsigned int)0x8c9ad761,
    (unsigned int)0x7a37a10c, (unsigned int)0x8e59f814, (unsigned int)0x89eb133c, (unsigned int)0xeecea927, (unsigned int)0x35b761c9,
    (unsigned int)0xede11ce5, (unsigned int)0x3c7a47b1, (unsigned int)0x599cd2df, (unsigned int)0x3f55f273, (unsigned int)0x791814ce,
    (unsigned int)0xbf73c737, (unsigned int)0xea53f7cd, (unsigned int)0x5b5ffdaa, (unsigned int)0x14df3d6f, (unsigned int)0x867844db,
    (unsigned int)0x81caaff3, (unsigned int)0x3eb968c4, (unsigned int)0x2c382434, (unsigned int)0x5fc2a340, (unsigned int)0x72161dc3,
    (unsigned int)0x0cbce225, (unsigned int)0x8b283c49, (unsigned int)0x41ff0d95, (unsigned int)0x7139a801, (unsigned int)0xde080cb3,
    (unsigned int)0x9cd8b4e4, (unsigned int)0x906456c1, (unsigned int)0x617bcb84, (unsigned int)0x70d532b6, (unsigned int)0x74486c5c,
    (unsigned int)0x42d0b857,
};
static const uint32_t Td2[256] = {
    (unsigned int)0xa75051f4, (unsigned int)0x65537e41, (unsigned int)0xa4c31a17, (unsigned int)0x5e963a27, (unsigned int)0x6bcb3bab,
    (unsigned int)0x45f11f9d, (unsigned int)0x58abacfa, (unsigned int)0x03934be3, (unsigned int)0xfa552030, (unsigned int)0x6df6ad76,
    (unsigned int)0x769188cc, (unsigned int)0x4c25f502, (unsigned int)0xd7fc4fe5, (unsigned int)0xcbd7c52a, (unsigned int)0x44802635,
    (unsigned int)0xa38fb562, (unsigned int)0x5a49deb1, (unsigned int)0x1b6725ba, (unsigned int)0x0e9845ea, (unsigned int)0xc0e15dfe,
    (unsigned int)0x7502c32f, (unsigned int)0xf012814c, (unsigned int)0x97a38d46, (unsigned int)0xf9c66bd3, (unsigned int)0x5fe7038f,
    (unsigned int)0x9c951592, (unsigned int)0x7aebbf6d, (unsigned int)0x59da9552, (unsigned int)0x832dd4be, (unsigned int)0x21d35874,
    (unsigned int)0x692949e0, (unsigned int)0xc8448ec9, (unsigned int)0x896a75c2, (unsigned int)0x7978f48e, (unsigned int)0x3e6b9958,
    (unsigned int)0x71dd27b9, (unsigned int)0x4fb6bee1, (unsigned int)0xad17f088, (unsigned int)0xac66c920, (unsigned int)0x3ab47dce,
    (unsigned int)0x4a1863df, (unsigned int)0x3182e51a, (unsigned int)0x33609751, (unsigned int)0x7f456253, (unsigned int)0x77e0b164,
    (unsigned int)0xae84bb6b, (unsigned int)0xa01cfe81, (unsigned int)0x2b94f908, (unsigned int)0x68587048, (unsigned int)0xfd198f45,
    (unsigned int)0x6c8794de, (unsigned int)0xf8b7527b, (unsigned int)0xd323ab73, (unsigned int)0x02e2724b, (unsigned int)0x8f57e31f,
    (unsigned int)0xab2a6655, (unsigned int)0x2807b2eb, (unsigned int)0xc2032fb5, (unsigned int)0x7b9a86c5, (unsigned int)0x08a5d337,
    (unsigned int)0x87f23028, (unsigned int)0xa5b223bf, (unsigned int)0x6aba0203, (unsigned int)0x825ced16, (unsigned int)0x1c2b8acf,
    (unsigned int)0xb492a779, (unsigned int)0xf2f0f307, (unsigned int)0xe2a14e69, (unsigned int)0xf4cd65da, (unsigned int)0xbed50605,
    (unsigned int)0x621fd134, (unsigned int)0xfe8ac4a6, (unsigned int)0x539d342e, (unsigned int)0x55a0a2f3, (unsigned int)0xe132058a,
    (unsigned int)0xeb75a4f6, (unsigned int)0xec390b83, (unsigned int)0xefaa4060, (unsigned int)0x9f065e71, (unsigned int)0x1051bd6e,

    (unsigned int)0x8af93e21, (unsigned int)0x063d96dd, (unsigned int)0x05aedd3e, (unsigned int)0xbd464de6, (unsigned int)0x8db59154,
    (unsigned int)0x5d0571c4, (unsigned int)0xd46f0406, (unsigned int)0x15ff6050, (unsigned int)0xfb241998, (unsigned int)0xe997d6bd,
    (unsigned int)0x43cc8940, (unsigned int)0x9e7767d9, (unsigned int)0x42bdb0e8, (unsigned int)0x8b880789, (unsigned int)0x5b38e719,
    (unsigned int)0xeedb79c8, (unsigned int)0x0a47a17c, (unsigned int)0x0fe97c42, (unsigned int)0x1ec9f884, (unsigned int)0x00000000,
    (unsigned int)0x86830980, (unsigned int)0xed48322b, (unsigned int)0x70ac1e11, (unsigned int)0x724e6c5a, (unsigned int)0xfffbfd0e,
    (unsigned int)0x38560f85, (unsigned int)0xd51e3dae, (unsigned int)0x3927362d, (unsigned int)0xd9640a0f, (unsigned int)0xa621685c,
    (unsigned int)0x54d19b5b, (unsigned int)0x2e3a2436, (unsigned int)0x67b10c0a, (unsigned int)0xe70f9357, (unsigned int)0x96d2b4ee,
    (unsigned int)0x919e1b9b, (unsigned int)0xc54f80c0, (unsigned int)0x20a261dc, (unsigned int)0x4b695a77, (unsigned int)0x1a161c12,
    (unsigned int)0xba0ae293, (unsigned int)0x2ae5c0a0, (unsigned int)0xe0433c22, (unsigned int)0x171d121b, (unsigned int)0x0d0b0e09,
    (unsigned int)0xc7adf28b, (unsigned int)0xa8b92db6, (unsigned int)0xa9c8141e, (unsigned int)0x198557f1, (unsigned int)0x074caf75,
    (unsigned int)0xddbbee99, (unsigned int)0x60fda37f, (unsigned int)0x269ff701, (unsigned int)0xf5bc5c72, (unsigned int)0x3bc54466,
    (unsigned int)0x7e345bfb, (unsigned int)0x29768b43, (unsigned int)0xc6dccb23, (unsigned int)0xfc68b6ed, (unsigned int)0xf163b8e4,
    (unsigned int)0xdccad731, (unsigned int)0x85104263, (unsigned int)0x22401397, (unsigned int)0x112084c6, (unsigned int)0x247d854a,
    (unsigned int)0x3df8d2bb, (unsigned int)0x3211aef9, (unsigned int)0xa16dc729, (unsigned int)0x2f4b1d9e, (unsigned int)0x30f3dcb2,
    (unsigned int)0x52ec0d86, (unsigned int)0xe3d077c1, (unsigned int)0x166c2bb3, (unsigned int)0xb999a970, (unsigned int)0x48fa1194,
    (unsigned int)0x642247e9, (unsigned int)0x8cc4a8fc, (unsigned int)0x3f1aa0f0, (unsigned int)0x2cd8567d, (unsigned int)0x90ef2233,
    (unsigned int)0x4ec78749, (unsigned int)0xd1c1d938, (unsigned int)0xa2fe8cca, (unsigned int)0x0b3698d4, (unsigned int)0x81cfa6f5,
    (unsigned int)0xde28a57a, (unsigned int)0x8e26dab7, (unsigned int)0xbfa43fad, (unsigned int)0x9de42c3a, (unsigned int)0x920d5078,
    (unsigned int)0xcc9b6a5f, (unsigned int)0x4662547e, (unsigned int)0x13c2f68d, (unsigned int)0xb8e890d8, (unsigned int)0xf75e2e39,
    (unsigned int)0xaff582c3, (unsigned int)0x80be9f5d, (unsigned int)0x937c69d0, (unsigned int)0x2da96fd5, (unsigned int)0x12b3cf25,
    (unsigned int)0x993bc8ac, (unsigned int)0x7da71018, (unsigned int)0x636ee89c, (unsigned int)0xbb7bdb3b, (unsigned int)0x7809cd26,
    (unsigned int)0x18f46e59, (unsigned int)0xb701ec9a, (unsigned int)0x9aa8834f, (unsigned int)0x6e65e695, (unsigned int)0xe67eaaff,
    (unsigned int)0xcf0821bc, (unsigned int)0xe8e6ef15, (unsigned int)0x9bd9bae7, (unsigned int)0x36ce4a6f, (unsigned int)0x09d4ea9f,
    (unsigned int)0x7cd629b0, (unsigned int)0xb2af31a4, (unsigned int)0x23312a3f, (unsigned int)0x9430c6a5, (unsigned int)0x66c035a2,
    (unsigned int)0xbc37744e, (unsigned int)0xcaa6fc82, (unsigned int)0xd0b0e090, (unsigned int)0xd81533a7, (unsigned int)0x984af104,
    (unsigned int)0xdaf741ec, (unsigned int)0x500e7fcd, (unsigned int)0xf62f1791, (unsigned int)0xd68d764d, (unsigned int)0xb04d43ef,
    (unsigned int)0x4d54ccaa, (unsigned int)0x04dfe496, (unsigned int)0xb5e39ed1, (unsigned int)0x881b4c6a, (unsigned int)0x1fb8c12c,
    (unsigned int)0x517f4665, (unsigned int)0xea049d5e, (unsigned int)0x355d018c, (unsigned int)0x7473fa87, (unsigned int)0x412efb0b,
    (unsigned int)0x1d5ab367, (unsigned int)0xd25292db, (unsigned int)0x5633e910, (unsigned int)0x47136dd6, (unsigned int)0x618c9ad7,
    (unsigned int)0x0c7a37a1, (unsigned int)0x148e59f8, (unsigned int)0x3c89eb13, (unsigned int)0x27eecea9, (unsigned int)0xc935b761,
    (unsigned int)0xe5ede11c, (unsigned int)0xb13c7a47, (unsigned int)0xdf599cd2, (unsigned int)0x733f55f2, (unsigned int)0xce791814,
    (unsigned int)0x37bf73c7, (unsigned int)0xcdea53f7, (unsigned int)0xaa5b5ffd, (unsigned int)0x6f14df3d, (unsigned int)0xdb867844,
    (unsigned int)0xf381caaf, (unsigned int)0xc43eb968, (unsigned int)0x342c3824, (unsigned int)0x405fc2a3, (unsigned int)0xc372161d,
    (unsigned int)0x250cbce2, (unsigned int)0x498b283c, (unsigned int)0x9541ff0d, (unsigned int)0x017139a8, (unsigned int)0xb3de080c,
    (unsigned int)0xe49cd8b4, (unsigned int)0xc1906456, (unsigned int)0x84617bcb, (unsigned int)0xb670d532, (unsigned int)0x5c74486c,
    (unsigned int)0x5742d0b8,
};
static const uint32_t Td3[256] = {
    (unsigned int)0xf4a75051, (unsigned int)0x4165537e, (unsigned int)0x17a4c31a, (unsigned int)0x275e963a, (unsigned int)0xab6bcb3b,
    (unsigned int)0x9d45f11f, (unsigned int)0xfa58abac, (unsigned int)0xe303934b, (unsigned int)0x30fa5520, (unsigned int)0x766df6ad,
    (unsigned int)0xcc769188, (unsigned int)0x024c25f5, (unsigned int)0xe5d7fc4f, (unsigned int)0x2acbd7c5, (unsigned int)0x35448026,
    (unsigned int)0x62a38fb5, (unsigned int)0xb15a49de, (unsigned int)0xba1b6725, (unsigned int)0xea0e9845, (unsigned int)0xfec0e15d,
    (unsigned int)0x2f7502c3, (unsigned int)0x4cf01281, (unsigned int)0x4697a38d, (unsigned int)0xd3f9c66b, (unsigned int)0x8f5fe703,
    (unsigned int)0x929c9515, (unsigned int)0x6d7aebbf, (unsigned int)0x5259da95, (unsigned int)0xbe832dd4, (unsigned int)0x7421d358,
    (unsigned int)0xe0692949, (unsigned int)0xc9c8448e, (unsigned int)0xc2896a75, (unsigned int)0x8e7978f4, (unsigned int)0x583e6b99,
    (unsigned int)0xb971dd27, (unsigned int)0xe14fb6be, (unsigned int)0x88ad17f0, (unsigned int)0x20ac66c9, (unsigned int)0xce3ab47d,
    (unsigned int)0xdf4a1863, (unsigned int)0x1a3182e5, (unsigned int)0x51336097, (unsigned int)0x537f4562, (unsigned int)0x6477e0b1,
    (unsigned int)0x6bae84bb, (unsigned int)0x81a01cfe, (unsigned int)0x082b94f9, (unsigned int)0x48685870, (unsigned int)0x45fd198f,
    (unsigned int)0xde6c8794, (unsigned int)0x7bf8b752, (unsigned int)0x73d323ab, (unsigned int)0x4b02e272, (unsigned int)0x1f8f57e3,
    (unsigned int)0x55ab2a66, (unsigned int)0xeb2807b2, (unsigned int)0xb5c2032f, (unsigned int)0xc57b9a86, (unsigned int)0x3708a5d3,
    (unsigned int)0x2887f230, (unsigned int)0xbfa5b223, (unsigned int)0x036aba02, (unsigned int)0x16825ced, (unsigned int)0xcf1c2b8a,
    (unsigned int)0x79b492a7, (unsigned int)0x07f2f0f3, (unsigned int)0x69e2a14e, (unsigned int)0xdaf4cd65, (unsigned int)0x05bed506,
    (unsigned int)0x34621fd1, (unsigned int)0xa6fe8ac4, (unsigned int)0x2e539d34, (unsigned int)0xf355a0a2, (unsigned int)0x8ae13205,
    (unsigned int)0xf6eb75a4, (unsigned int)0x83ec390b, (unsigned int)0x60efaa40, (unsigned int)0x719f065e, (unsigned int)0x6e1051bd,
    (unsigned int)0x218af93e, (unsigned int)0xdd063d96, (unsigned int)0x3e05aedd, (unsigned int)0xe6bd464d, (unsigned int)0x548db591,
    (unsigned int)0xc45d0571, (unsigned int)0x06d46f04, (unsigned int)0x5015ff60, (unsigned int)0x98fb2419, (unsigned int)0xbde997d6,
    (unsigned int)0x4043cc89, (unsigned int)0xd99e7767, (unsigned int)0xe842bdb0, (unsigned int)0x898b8807, (unsigned int)0x195b38e7,
    (unsigned int)0xc8eedb79, (unsigned int)0x7c0a47a1, (unsigned int)0x420fe97c, (unsigned int)0x841ec9f8, (unsigned int)0x00000000,
    (unsigned int)0x80868309, (unsigned int)0x2bed4832, (unsigned int)0x1170ac1e, (unsigned int)0x5a724e6c, (unsigned int)0x0efffbfd,
    (unsigned int)0x8538560f, (unsigned int)0xaed51e3d, (unsigned int)0x2d392736, (unsigned int)0x0fd9640a, (unsigned int)0x5ca62168,
    (unsigned int)0x5b54d19b, (unsigned int)0x362e3a24, (unsigned int)0x0a67b10c, (unsigned int)0x57e70f93, (unsigned int)0xee96d2b4,
    (unsigned int)0x9b919e1b, (unsigned int)0xc0c54f80, (unsigned int)0xdc20a261, (unsigned int)0x774b695a, (unsigned int)0x121a161c,
    (unsigned int)0x93ba0ae2, (unsigned int)0xa02ae5c0, (unsigned int)0x22e0433c, (unsigned int)0x1b171d12, (unsigned int)0x090d0b0e,
    (unsigned int)0x8bc7adf2, (unsigned int)0xb6a8b92d, (unsigned int)0x1ea9c814, (unsigned int)0xf1198557, (unsigned int)0x75074caf,
    (unsigned int)0x99ddbbee, (unsigned int)0x7f60fda3, (unsigned int)0x01269ff7, (unsigned int)0x72f5bc5c, (unsigned int)0x663bc544,
    (unsigned int)0xfb7e345b, (unsigned int)0x4329768b, (unsigned int)0x23c6dccb, (unsigned int)0xedfc68b6, (unsigned int)0xe4f163b8,
    (unsigned int)0x31dccad7, (unsigned int)0x63851042, (unsigned int)0x97224013, (unsigned int)0xc6112084, (unsigned int)0x4a247d85,
    (unsigned int)0xbb3df8d2, (unsigned int)0xf93211ae, (unsigned int)0x29a16dc7, (unsigned int)0x9e2f4b1d, (unsigned int)0xb230f3dc,
    (unsigned int)0x8652ec0d, (unsigned int)0xc1e3d077, (unsigned int)0xb3166c2b, (unsigned int)0x70b999a9, (unsigned int)0x9448fa11,
    (unsigned int)0xe9642247, (unsigned int)0xfc8cc4a8, (unsigned int)0xf03f1aa0, (unsigned int)0x7d2cd856, (unsigned int)0x3390ef22,
    (unsigned int)0x494ec787, (unsigned int)0x38d1c1d9, (unsigned int)0xcaa2fe8c, (unsigned int)0xd40b3698, (unsigned int)0xf581cfa6,
    (unsigned int)0x7ade28a5, (unsigned int)0xb78e26da, (unsigned int)0xadbfa43f, (unsigned int)0x3a9de42c, (unsigned int)0x78920d50,
    (unsigned int)0x5fcc9b6a, (unsigned int)0x7e466254, (unsigned int)0x8d13c2f6, (unsigned int)0xd8b8e890, (unsigned int)0x39f75e2e,
    (unsigned int)0xc3aff582, (unsigned int)0x5d80be9f, (unsigned int)0xd0937c69, (unsigned int)0xd52da96f, (unsigned int)0x2512b3cf,
    (unsigned int)0xac993bc8, (unsigned int)0x187da710, (unsigned int)0x9c636ee8, (unsigned int)0x3bbb7bdb, (unsigned int)0x267809cd,
    (unsigned int)0x5918f46e, (unsigned int)0x9ab701ec, (unsigned int)0x4f9aa883, (unsigned int)0x956e65e6, (unsigned int)0xffe67eaa,
    (unsigned int)0xbccf0821, (unsigned int)0x15e8e6ef, (unsigned int)0xe79bd9ba, (unsigned int)0x6f36ce4a, (unsigned int)0x9f09d4ea,
    (unsigned int)0xb07cd629, (unsigned int)0xa4b2af31, (unsigned int)0x3f23312a, (unsigned int)0xa59430c6, (unsigned int)0xa266c035,
    (unsigned int)0x4ebc3774, (unsigned int)0x82caa6fc, (unsigned int)0x90d0b0e0, (unsigned int)0xa7d81533, (unsigned int)0x04984af1,
    (unsigned int)0xecdaf741, (unsigned int)0xcd500e7f, (unsigned int)0x91f62f17, (unsigned int)0x4dd68d76, (unsigned int)0xefb04d43,
    (unsigned int)0xaa4d54cc, (unsigned int)0x9604dfe4, (unsigned int)0xd1b5e39e, (unsigned int)0x6a881b4c, (unsigned int)0x2c1fb8c1,
    (unsigned int)0x65517f46, (unsigned int)0x5eea049d, (unsigned int)0x8c355d01, (unsigned int)0x877473fa, (unsigned int)0x0b412efb,
    (unsigned int)0x671d5ab3, (unsigned int)0xdbd25292, (unsigned int)0x105633e9, (unsigned int)0xd647136d, (unsigned int)0xd7618c9a,
    (unsigned int)0xa10c7a37, (unsigned int)0xf8148e59, (unsigned int)0x133c89eb, (unsigned int)0xa927eece, (unsigned int)0x61c935b7,
    (unsigned int)0x1ce5ede1, (unsigned int)0x47b13c7a, (unsigned int)0xd2df599c, (unsigned int)0xf2733f55, (unsigned int)0x14ce7918,
    (unsigned int)0xc737bf73, (unsigned int)0xf7cdea53, (unsigned int)0xfdaa5b5f, (unsigned int)0x3d6f14df, (unsigned int)0x44db8678,
    (unsigned int)0xaff381ca, (unsigned int)0x68c43eb9, (unsigned int)0x24342c38, (unsigned int)0xa3405fc2, (unsigned int)0x1dc37216,
    (unsigned int)0xe2250cbc, (unsigned int)0x3c498b28, (unsigned int)0x0d9541ff, (unsigned int)0xa8017139, (unsigned int)0x0cb3de08,
    (unsigned int)0xb4e49cd8, (unsigned int)0x56c19064, (unsigned int)0xcb84617b, (unsigned int)0x32b670d5, (unsigned int)0x6c5c7448,
    (unsigned int)0xb85742d0,
};
static const uint32_t Td4[256] = {
    (unsigned int)0x52525252, (unsigned int)0x09090909, (unsigned int)0x6a6a6a6a, (unsigned int)0xd5d5d5d5, (unsigned int)0x30303030,
    (unsigned int)0x36363636, (unsigned int)0xa5a5a5a5, (unsigned int)0x38383838, (unsigned int)0xbfbfbfbf, (unsigned int)0x40404040,
    (unsigned int)0xa3a3a3a3, (unsigned int)0x9e9e9e9e, (unsigned int)0x81818181, (unsigned int)0xf3f3f3f3, (unsigned int)0xd7d7d7d7,
    (unsigned int)0xfbfbfbfb, (unsigned int)0x7c7c7c7c, (unsigned int)0xe3e3e3e3, (unsigned int)0x39393939, (unsigned int)0x82828282,
    (unsigned int)0x9b9b9b9b, (unsigned int)0x2f2f2f2f, (unsigned int)0xffffffff, (unsigned int)0x87878787, (unsigned int)0x34343434,
    (unsigned int)0x8e8e8e8e, (unsigned int)0x43434343, (unsigned int)0x44444444, (unsigned int)0xc4c4c4c4, (unsigned int)0xdededede,
    (unsigned int)0xe9e9e9e9, (unsigned int)0xcbcbcbcb, (unsigned int)0x54545454, (unsigned int)0x7b7b7b7b, (unsigned int)0x94949494,
    (unsigned int)0x32323232, (unsigned int)0xa6a6a6a6, (unsigned int)0xc2c2c2c2, (unsigned int)0x23232323, (unsigned int)0x3d3d3d3d,
    (unsigned int)0xeeeeeeee, (unsigned int)0x4c4c4c4c, (unsigned int)0x95959595, (unsigned int)0x0b0b0b0b, (unsigned int)0x42424242,
    (unsigned int)0xfafafafa, (unsigned int)0xc3c3c3c3, (unsigned int)0x4e4e4e4e, (unsigned int)0x08080808, (unsigned int)0x2e2e2e2e,
    (unsigned int)0xa1a1a1a1, (unsigned int)0x66666666, (unsigned int)0x28282828, (unsigned int)0xd9d9d9d9, (unsigned int)0x24242424,
    (unsigned int)0xb2b2b2b2, (unsigned int)0x76767676, (unsigned int)0x5b5b5b5b, (unsigned int)0xa2a2a2a2, (unsigned int)0x49494949,
    (unsigned int)0x6d6d6d6d, (unsigned int)0x8b8b8b8b, (unsigned int)0xd1d1d1d1, (unsigned int)0x25252525, (unsigned int)0x72727272,
    (unsigned int)0xf8f8f8f8, (unsigned int)0xf6f6f6f6, (unsigned int)0x64646464, (unsigned int)0x86868686, (unsigned int)0x68686868,
    (unsigned int)0x98989898, (unsigned int)0x16161616, (unsigned int)0xd4d4d4d4, (unsigned int)0xa4a4a4a4, (unsigned int)0x5c5c5c5c,
    (unsigned int)0xcccccccc, (unsigned int)0x5d5d5d5d, (unsigned int)0x65656565, (unsigned int)0xb6b6b6b6, (unsigned int)0x92929292,
    (unsigned int)0x6c6c6c6c, (unsigned int)0x70707070, (unsigned int)0x48484848, (unsigned int)0x50505050, (unsigned int)0xfdfdfdfd,
    (unsigned int)0xedededed, (unsigned int)0xb9b9b9b9, (unsigned int)0xdadadada, (unsigned int)0x5e5e5e5e, (unsigned int)0x15151515,
    (unsigned int)0x46464646, (unsigned int)0x57575757, (unsigned int)0xa7a7a7a7, (unsigned int)0x8d8d8d8d, (unsigned int)0x9d9d9d9d,
    (unsigned int)0x84848484, (unsigned int)0x90909090, (unsigned int)0xd8d8d8d8, (unsigned int)0xabababab, (unsigned int)0x00000000,
    (unsigned int)0x8c8c8c8c, (unsigned int)0xbcbcbcbc, (unsigned int)0xd3d3d3d3, (unsigned int)0x0a0a0a0a, (unsigned int)0xf7f7f7f7,
    (unsigned int)0xe4e4e4e4, (unsigned int)0x58585858, (unsigned int)0x05050505, (unsigned int)0xb8b8b8b8, (unsigned int)0xb3b3b3b3,
    (unsigned int)0x45454545, (unsigned int)0x06060606, (unsigned int)0xd0d0d0d0, (unsigned int)0x2c2c2c2c, (unsigned int)0x1e1e1e1e,
    (unsigned int)0x8f8f8f8f, (unsigned int)0xcacacaca, (unsigned int)0x3f3f3f3f, (unsigned int)0x0f0f0f0f, (unsigned int)0x02020202,
    (unsigned int)0xc1c1c1c1, (unsigned int)0xafafafaf, (unsigned int)0xbdbdbdbd, (unsigned int)0x03030303, (unsigned int)0x01010101,
    (unsigned int)0x13131313, (unsigned int)0x8a8a8a8a, (unsigned int)0x6b6b6b6b, (unsigned int)0x3a3a3a3a, (unsigned int)0x91919191,
    (unsigned int)0x11111111, (unsigned int)0x41414141, (unsigned int)0x4f4f4f4f, (unsigned int)0x67676767, (unsigned int)0xdcdcdcdc,
    (unsigned int)0xeaeaeaea, (unsigned int)0x97979797, (unsigned int)0xf2f2f2f2, (unsigned int)0xcfcfcfcf, (unsigned int)0xcececece,
    (unsigned int)0xf0f0f0f0, (unsigned int)0xb4b4b4b4, (unsigned int)0xe6e6e6e6, (unsigned int)0x73737373, (unsigned int)0x96969696,
    (unsigned int)0xacacacac, (unsigned int)0x74747474, (unsigned int)0x22222222, (unsigned int)0xe7e7e7e7, (unsigned int)0xadadadad,
    (unsigned int)0x35353535, (unsigned int)0x85858585, (unsigned int)0xe2e2e2e2, (unsigned int)0xf9f9f9f9, (unsigned int)0x37373737,
    (unsigned int)0xe8e8e8e8, (unsigned int)0x1c1c1c1c, (unsigned int)0x75757575, (unsigned int)0xdfdfdfdf, (unsigned int)0x6e6e6e6e,
    (unsigned int)0x47474747, (unsigned int)0xf1f1f1f1, (unsigned int)0x1a1a1a1a, (unsigned int)0x71717171, (unsigned int)0x1d1d1d1d,
    (unsigned int)0x29292929, (unsigned int)0xc5c5c5c5, (unsigned int)0x89898989, (unsigned int)0x6f6f6f6f, (unsigned int)0xb7b7b7b7,
    (unsigned int)0x62626262, (unsigned int)0x0e0e0e0e, (unsigned int)0xaaaaaaaa, (unsigned int)0x18181818, (unsigned int)0xbebebebe,
    (unsigned int)0x1b1b1b1b, (unsigned int)0xfcfcfcfc, (unsigned int)0x56565656, (unsigned int)0x3e3e3e3e, (unsigned int)0x4b4b4b4b,
    (unsigned int)0xc6c6c6c6, (unsigned int)0xd2d2d2d2, (unsigned int)0x79797979, (unsigned int)0x20202020, (unsigned int)0x9a9a9a9a,
    (unsigned int)0xdbdbdbdb, (unsigned int)0xc0c0c0c0, (unsigned int)0xfefefefe, (unsigned int)0x78787878, (unsigned int)0xcdcdcdcd,
    (unsigned int)0x5a5a5a5a, (unsigned int)0xf4f4f4f4, (unsigned int)0x1f1f1f1f, (unsigned int)0xdddddddd, (unsigned int)0xa8a8a8a8,
    (unsigned int)0x33333333, (unsigned int)0x88888888, (unsigned int)0x07070707, (unsigned int)0xc7c7c7c7, (unsigned int)0x31313131,
    (unsigned int)0xb1b1b1b1, (unsigned int)0x12121212, (unsigned int)0x10101010, (unsigned int)0x59595959, (unsigned int)0x27272727,
    (unsigned int)0x80808080, (unsigned int)0xecececec, (unsigned int)0x5f5f5f5f, (unsigned int)0x60606060, (unsigned int)0x51515151,
    (unsigned int)0x7f7f7f7f, (unsigned int)0xa9a9a9a9, (unsigned int)0x19191919, (unsigned int)0xb5b5b5b5, (unsigned int)0x4a4a4a4a,
    (unsigned int)0x0d0d0d0d, (unsigned int)0x2d2d2d2d, (unsigned int)0xe5e5e5e5, (unsigned int)0x7a7a7a7a, (unsigned int)0x9f9f9f9f,
    (unsigned int)0x93939393, (unsigned int)0xc9c9c9c9, (unsigned int)0x9c9c9c9c, (unsigned int)0xefefefef, (unsigned int)0xa0a0a0a0,
    (unsigned int)0xe0e0e0e0, (unsigned int)0x3b3b3b3b, (unsigned int)0x4d4d4d4d, (unsigned int)0xaeaeaeae, (unsigned int)0x2a2a2a2a,
    (unsigned int)0xf5f5f5f5, (unsigned int)0xb0b0b0b0, (unsigned int)0xc8c8c8c8, (unsigned int)0xebebebeb, (unsigned int)0xbbbbbbbb,
    (unsigned int)0x3c3c3c3c, (unsigned int)0x83838383, (unsigned int)0x53535353, (unsigned int)0x99999999, (unsigned int)0x61616161,
    (unsigned int)0x17171717, (unsigned int)0x2b2b2b2b, (unsigned int)0x04040404, (unsigned int)0x7e7e7e7e, (unsigned int)0xbabababa,
    (unsigned int)0x77777777, (unsigned int)0xd6d6d6d6, (unsigned int)0x26262626, (unsigned int)0xe1e1e1e1, (unsigned int)0x69696969,
    (unsigned int)0x14141414, (unsigned int)0x63636363, (unsigned int)0x55555555, (unsigned int)0x21212121, (unsigned int)0x0c0c0c0c,
    (unsigned int)0x7d7d7d7d,
};
static const uint32_t rcon[] = {
    0x01000000, 0x02000000, 0x04000000, 0x08000000, 0x10000000, 0x20000000,
    0x40000000, 0x80000000, 0x1B000000, 0x36000000, /* for 128-bit blocks, Rijndael never uses more than 10 rcon values */
};

#define SWAP(x) (_lrotl(x, 8) & 0x00ff00ff | _lrotr(x, 8) & 0xff00ff00)

#define GETU32(pt)                                                                                 \
    (((uint32_t)(pt)[0] << 24) ^ ((uint32_t)(pt)[1] << 16) ^ ((uint32_t)(pt)[2] << 8) ^ ((uint32_t)(pt)[3]))
#define PUTU32(ct, st)                                                                             \
    {                                                                                              \
        (ct)[0] = (uint8_t)((st) >> 24);                                                                \
        (ct)[1] = (uint8_t)((st) >> 16);                                                                \
        (ct)[2] = (uint8_t)((st) >> 8);                                                                 \
        (ct)[3] = (uint8_t)(st);                                                                        \
    }

/**
 * Expand the cipher key into the encryption key schedule.
 *
 * @return	the number of rounds for the given cipher key size.
 */
int __db_rijndaelKeySetupEnc(
    uint32_t *rk, /* rk[4*(Nr + 1)] */
    const uint8_t *cipherKey,
    int keyBits)
{
    int i = 0;
    uint32_t temp;

    rk[0] = GETU32(cipherKey);
    rk[1] = GETU32(cipherKey + 4);
    rk[2] = GETU32(cipherKey + 8);
    rk[3] = GETU32(cipherKey + 12);
    if (keyBits == 128) {
        for (;;) {
            temp = rk[3];
            rk[4] = rk[0] ^ (Te4[(temp >> 16) & 0xff] & 0xff000000) ^
                    (Te4[(temp >> 8) & 0xff] & 0x00ff0000) ^ (Te4[(temp) & 0xff] & 0x0000ff00) ^
                    (Te4[(temp >> 24)] & 0x000000ff) ^ rcon[i];
            rk[5] = rk[1] ^ rk[4];
            rk[6] = rk[2] ^ rk[5];
            rk[7] = rk[3] ^ rk[6];
            if (++i == 10) {
                return 10;
            }
            rk += 4;
        }
    }
    rk[4] = GETU32(cipherKey + 16);
    rk[5] = GETU32(cipherKey + 20);
    if (keyBits == 192) {
        for (;;) {
            temp = rk[5];
            rk[6] = rk[0] ^ (Te4[(temp >> 16) & 0xff] & 0xff000000) ^
                    (Te4[(temp >> 8) & 0xff] & 0x00ff0000) ^ (Te4[(temp) & 0xff] & 0x0000ff00) ^
                    (Te4[(temp >> 24)] & 0x000000ff) ^ rcon[i];
            rk[7] = rk[1] ^ rk[6];
            rk[8] = rk[2] ^ rk[7];
            rk[9] = rk[3] ^ rk[8];
            if (++i == 8) {
                return 12;
            }
            rk[10] = rk[4] ^ rk[9];
            rk[11] = rk[5] ^ rk[10];
            rk += 6;
        }
    }
    rk[6] = GETU32(cipherKey + 24);
    rk[7] = GETU32(cipherKey + 28);
    if (keyBits == 256) {
        for (;;) {
            temp = rk[7];
            rk[8] = rk[0] ^ (Te4[(temp >> 16) & 0xff] & 0xff000000) ^
                    (Te4[(temp >> 8) & 0xff] & 0x00ff0000) ^ (Te4[(temp) & 0xff] & 0x0000ff00) ^
                    (Te4[(temp >> 24)] & 0x000000ff) ^ rcon[i];
            rk[9] = rk[1] ^ rk[8];
            rk[10] = rk[2] ^ rk[9];
            rk[11] = rk[3] ^ rk[10];
            if (++i == 7) {
                return 14;
            }
            temp = rk[11];
            rk[12] = rk[4] ^ (Te4[(temp >> 24)] & 0xff000000) ^
                     (Te4[(temp >> 16) & 0xff] & 0x00ff0000) ^
                     (Te4[(temp >> 8) & 0xff] & 0x0000ff00) ^ (Te4[(temp) & 0xff] & 0x000000ff);
            rk[13] = rk[5] ^ rk[12];
            rk[14] = rk[6] ^ rk[13];
            rk[15] = rk[7] ^ rk[14];

            rk += 8;
        }
    }
    return 0;
}

/**
 * Expand the cipher key into the decryption key schedule.
 *
 * @return	the number of rounds for the given cipher key size.
 */
int __db_rijndaelKeySetupDec(
    uint32_t *rk, /* rk[4*(Nr + 1)] */
    const uint8_t *cipherKey,
    int keyBits)
{
    int Nr, i, j;
    uint32_t temp;

    /* expand the cipher key: */
    Nr = __db_rijndaelKeySetupEnc(rk, cipherKey, keyBits);
    /* invert the order of the round keys: */
    for (i = 0, j = 4 * Nr; i < j; i += 4, j -= 4) {
        temp = rk[i];
        rk[i] = rk[j];
        rk[j] = temp;
        temp = rk[i + 1];
        rk[i + 1] = rk[j + 1];
        rk[j + 1] = temp;
        temp = rk[i + 2];
        rk[i + 2] = rk[j + 2];
        rk[j + 2] = temp;
        temp = rk[i + 3];
        rk[i + 3] = rk[j + 3];
        rk[j + 3] = temp;
    }
    /* apply the inverse MixColumn transform to all round keys but the first and the last: */
    for (i = 1; i < Nr; i++) {
        rk += 4;
        rk[0] = Td0[Te4[(rk[0] >> 24)] & 0xff] ^ Td1[Te4[(rk[0] >> 16) & 0xff] & 0xff] ^
                Td2[Te4[(rk[0] >> 8) & 0xff] & 0xff] ^ Td3[Te4[(rk[0]) & 0xff] & 0xff];
        rk[1] = Td0[Te4[(rk[1] >> 24)] & 0xff] ^ Td1[Te4[(rk[1] >> 16) & 0xff] & 0xff] ^
                Td2[Te4[(rk[1] >> 8) & 0xff] & 0xff] ^ Td3[Te4[(rk[1]) & 0xff] & 0xff];
        rk[2] = Td0[Te4[(rk[2] >> 24)] & 0xff] ^ Td1[Te4[(rk[2] >> 16) & 0xff] & 0xff] ^
                Td2[Te4[(rk[2] >> 8) & 0xff] & 0xff] ^ Td3[Te4[(rk[2]) & 0xff] & 0xff];
        rk[3] = Td0[Te4[(rk[3] >> 24)] & 0xff] ^ Td1[Te4[(rk[3] >> 16) & 0xff] & 0xff] ^
                Td2[Te4[(rk[3] >> 8) & 0xff] & 0xff] ^ Td3[Te4[(rk[3]) & 0xff] & 0xff];
    }
    return Nr;
}

void __db_rijndaelEncrypt(
    uint32_t *rk, /* rk[4*(Nr + 1)] */
    int Nr,
    const uint8_t *pt,
    uint8_t *ct)
{
    uint32_t s0, s1, s2, s3, t0, t1, t2, t3;
#ifndef FULL_UNROLL
    int r;
#endif /* ?FULL_UNROLL */

    /*
     * map byte array block to cipher state
     * and add initial round key:
     */
    s0 = GETU32(pt) ^ rk[0];
    s1 = GETU32(pt + 4) ^ rk[1];
    s2 = GETU32(pt + 8) ^ rk[2];
    s3 = GETU32(pt + 12) ^ rk[3];
#ifdef FULL_UNROLL
    /* round 1: */
    t0 = Te0[s0 >> 24] ^ Te1[(s1 >> 16) & 0xff] ^ Te2[(s2 >> 8) & 0xff] ^ Te3[s3 & 0xff] ^ rk[4];
    t1 = Te0[s1 >> 24] ^ Te1[(s2 >> 16) & 0xff] ^ Te2[(s3 >> 8) & 0xff] ^ Te3[s0 & 0xff] ^ rk[5];
    t2 = Te0[s2 >> 24] ^ Te1[(s3 >> 16) & 0xff] ^ Te2[(s0 >> 8) & 0xff] ^ Te3[s1 & 0xff] ^ rk[6];
    t3 = Te0[s3 >> 24] ^ Te1[(s0 >> 16) & 0xff] ^ Te2[(s1 >> 8) & 0xff] ^ Te3[s2 & 0xff] ^ rk[7];
    /* round 2: */
    s0 = Te0[t0 >> 24] ^ Te1[(t1 >> 16) & 0xff] ^ Te2[(t2 >> 8) & 0xff] ^ Te3[t3 & 0xff] ^ rk[8];
    s1 = Te0[t1 >> 24] ^ Te1[(t2 >> 16) & 0xff] ^ Te2[(t3 >> 8) & 0xff] ^ Te3[t0 & 0xff] ^ rk[9];
    s2 = Te0[t2 >> 24] ^ Te1[(t3 >> 16) & 0xff] ^ Te2[(t0 >> 8) & 0xff] ^ Te3[t1 & 0xff] ^ rk[10];
    s3 = Te0[t3 >> 24] ^ Te1[(t0 >> 16) & 0xff] ^ Te2[(t1 >> 8) & 0xff] ^ Te3[t2 & 0xff] ^ rk[11];
    /* round 3: */
    t0 = Te0[s0 >> 24] ^ Te1[(s1 >> 16) & 0xff] ^ Te2[(s2 >> 8) & 0xff] ^ Te3[s3 & 0xff] ^ rk[12];
    t1 = Te0[s1 >> 24] ^ Te1[(s2 >> 16) & 0xff] ^ Te2[(s3 >> 8) & 0xff] ^ Te3[s0 & 0xff] ^ rk[13];
    t2 = Te0[s2 >> 24] ^ Te1[(s3 >> 16) & 0xff] ^ Te2[(s0 >> 8) & 0xff] ^ Te3[s1 & 0xff] ^ rk[14];
    t3 = Te0[s3 >> 24] ^ Te1[(s0 >> 16) & 0xff] ^ Te2[(s1 >> 8) & 0xff] ^ Te3[s2 & 0xff] ^ rk[15];
    /* round 4: */
    s0 = Te0[t0 >> 24] ^ Te1[(t1 >> 16) & 0xff] ^ Te2[(t2 >> 8) & 0xff] ^ Te3[t3 & 0xff] ^ rk[16];
    s1 = Te0[t1 >> 24] ^ Te1[(t2 >> 16) & 0xff] ^ Te2[(t3 >> 8) & 0xff] ^ Te3[t0 & 0xff] ^ rk[17];
    s2 = Te0[t2 >> 24] ^ Te1[(t3 >> 16) & 0xff] ^ Te2[(t0 >> 8) & 0xff] ^ Te3[t1 & 0xff] ^ rk[18];
    s3 = Te0[t3 >> 24] ^ Te1[(t0 >> 16) & 0xff] ^ Te2[(t1 >> 8) & 0xff] ^ Te3[t2 & 0xff] ^ rk[19];
    /* round 5: */
    t0 = Te0[s0 >> 24] ^ Te1[(s1 >> 16) & 0xff] ^ Te2[(s2 >> 8) & 0xff] ^ Te3[s3 & 0xff] ^ rk[20];
    t1 = Te0[s1 >> 24] ^ Te1[(s2 >> 16) & 0xff] ^ Te2[(s3 >> 8) & 0xff] ^ Te3[s0 & 0xff] ^ rk[21];
    t2 = Te0[s2 >> 24] ^ Te1[(s3 >> 16) & 0xff] ^ Te2[(s0 >> 8) & 0xff] ^ Te3[s1 & 0xff] ^ rk[22];
    t3 = Te0[s3 >> 24] ^ Te1[(s0 >> 16) & 0xff] ^ Te2[(s1 >> 8) & 0xff] ^ Te3[s2 & 0xff] ^ rk[23];
    /* round 6: */
    s0 = Te0[t0 >> 24] ^ Te1[(t1 >> 16) & 0xff] ^ Te2[(t2 >> 8) & 0xff] ^ Te3[t3 & 0xff] ^ rk[24];
    s1 = Te0[t1 >> 24] ^ Te1[(t2 >> 16) & 0xff] ^ Te2[(t3 >> 8) & 0xff] ^ Te3[t0 & 0xff] ^ rk[25];
    s2 = Te0[t2 >> 24] ^ Te1[(t3 >> 16) & 0xff] ^ Te2[(t0 >> 8) & 0xff] ^ Te3[t1 & 0xff] ^ rk[26];
    s3 = Te0[t3 >> 24] ^ Te1[(t0 >> 16) & 0xff] ^ Te2[(t1 >> 8) & 0xff] ^ Te3[t2 & 0xff] ^ rk[27];
    /* round 7: */
    t0 = Te0[s0 >> 24] ^ Te1[(s1 >> 16) & 0xff] ^ Te2[(s2 >> 8) & 0xff] ^ Te3[s3 & 0xff] ^ rk[28];
    t1 = Te0[s1 >> 24] ^ Te1[(s2 >> 16) & 0xff] ^ Te2[(s3 >> 8) & 0xff] ^ Te3[s0 & 0xff] ^ rk[29];
    t2 = Te0[s2 >> 24] ^ Te1[(s3 >> 16) & 0xff] ^ Te2[(s0 >> 8) & 0xff] ^ Te3[s1 & 0xff] ^ rk[30];
    t3 = Te0[s3 >> 24] ^ Te1[(s0 >> 16) & 0xff] ^ Te2[(s1 >> 8) & 0xff] ^ Te3[s2 & 0xff] ^ rk[31];
    /* round 8: */
    s0 = Te0[t0 >> 24] ^ Te1[(t1 >> 16) & 0xff] ^ Te2[(t2 >> 8) & 0xff] ^ Te3[t3 & 0xff] ^ rk[32];
    s1 = Te0[t1 >> 24] ^ Te1[(t2 >> 16) & 0xff] ^ Te2[(t3 >> 8) & 0xff] ^ Te3[t0 & 0xff] ^ rk[33];
    s2 = Te0[t2 >> 24] ^ Te1[(t3 >> 16) & 0xff] ^ Te2[(t0 >> 8) & 0xff] ^ Te3[t1 & 0xff] ^ rk[34];
    s3 = Te0[t3 >> 24] ^ Te1[(t0 >> 16) & 0xff] ^ Te2[(t1 >> 8) & 0xff] ^ Te3[t2 & 0xff] ^ rk[35];
    /* round 9: */
    t0 = Te0[s0 >> 24] ^ Te1[(s1 >> 16) & 0xff] ^ Te2[(s2 >> 8) & 0xff] ^ Te3[s3 & 0xff] ^ rk[36];
    t1 = Te0[s1 >> 24] ^ Te1[(s2 >> 16) & 0xff] ^ Te2[(s3 >> 8) & 0xff] ^ Te3[s0 & 0xff] ^ rk[37];
    t2 = Te0[s2 >> 24] ^ Te1[(s3 >> 16) & 0xff] ^ Te2[(s0 >> 8) & 0xff] ^ Te3[s1 & 0xff] ^ rk[38];
    t3 = Te0[s3 >> 24] ^ Te1[(s0 >> 16) & 0xff] ^ Te2[(s1 >> 8) & 0xff] ^ Te3[s2 & 0xff] ^ rk[39];
    if (Nr > 10) {
        /* round 10: */
        s0 = Te0[t0 >> 24] ^ Te1[(t1 >> 16) & 0xff] ^ Te2[(t2 >> 8) & 0xff] ^ Te3[t3 & 0xff] ^
             rk[40];
        s1 = Te0[t1 >> 24] ^ Te1[(t2 >> 16) & 0xff] ^ Te2[(t3 >> 8) & 0xff] ^ Te3[t0 & 0xff] ^
             rk[41];
        s2 = Te0[t2 >> 24] ^ Te1[(t3 >> 16) & 0xff] ^ Te2[(t0 >> 8) & 0xff] ^ Te3[t1 & 0xff] ^
             rk[42];
        s3 = Te0[t3 >> 24] ^ Te1[(t0 >> 16) & 0xff] ^ Te2[(t1 >> 8) & 0xff] ^ Te3[t2 & 0xff] ^
             rk[43];
        /* round 11: */
        t0 = Te0[s0 >> 24] ^ Te1[(s1 >> 16) & 0xff] ^ Te2[(s2 >> 8) & 0xff] ^ Te3[s3 & 0xff] ^
             rk[44];
        t1 = Te0[s1 >> 24] ^ Te1[(s2 >> 16) & 0xff] ^ Te2[(s3 >> 8) & 0xff] ^ Te3[s0 & 0xff] ^
             rk[45];
        t2 = Te0[s2 >> 24] ^ Te1[(s3 >> 16) & 0xff] ^ Te2[(s0 >> 8) & 0xff] ^ Te3[s1 & 0xff] ^
             rk[46];
        t3 = Te0[s3 >> 24] ^ Te1[(s0 >> 16) & 0xff] ^ Te2[(s1 >> 8) & 0xff] ^ Te3[s2 & 0xff] ^
             rk[47];
        if (Nr > 12) {
            /* round 12: */
            s0 = Te0[t0 >> 24] ^ Te1[(t1 >> 16) & 0xff] ^ Te2[(t2 >> 8) & 0xff] ^ Te3[t3 & 0xff] ^
                 rk[48];
            s1 = Te0[t1 >> 24] ^ Te1[(t2 >> 16) & 0xff] ^ Te2[(t3 >> 8) & 0xff] ^ Te3[t0 & 0xff] ^
                 rk[49];
            s2 = Te0[t2 >> 24] ^ Te1[(t3 >> 16) & 0xff] ^ Te2[(t0 >> 8) & 0xff] ^ Te3[t1 & 0xff] ^
                 rk[50];
            s3 = Te0[t3 >> 24] ^ Te1[(t0 >> 16) & 0xff] ^ Te2[(t1 >> 8) & 0xff] ^ Te3[t2 & 0xff] ^
                 rk[51];
            /* round 13: */
            t0 = Te0[s0 >> 24] ^ Te1[(s1 >> 16) & 0xff] ^ Te2[(s2 >> 8) & 0xff] ^ Te3[s3 & 0xff] ^
                 rk[52];
            t1 = Te0[s1 >> 24] ^ Te1[(s2 >> 16) & 0xff] ^ Te2[(s3 >> 8) & 0xff] ^ Te3[s0 & 0xff] ^
                 rk[53];
            t2 = Te0[s2 >> 24] ^ Te1[(s3 >> 16) & 0xff] ^ Te2[(s0 >> 8) & 0xff] ^ Te3[s1 & 0xff] ^
                 rk[54];
            t3 = Te0[s3 >> 24] ^ Te1[(s0 >> 16) & 0xff] ^ Te2[(s1 >> 8) & 0xff] ^ Te3[s2 & 0xff] ^
                 rk[55];
        }
    }
    rk += Nr << 2;
#else  /* !FULL_UNROLL */
    /*
     * Nr - 1 full rounds:
     */
    r = Nr >> 1;
    for (;;) {
        t0 = Te0[(s0 >> 24)] ^ Te1[(s1 >> 16) & 0xff] ^ Te2[(s2 >> 8) & 0xff] ^ Te3[(s3) & 0xff] ^
             rk[4];
        t1 = Te0[(s1 >> 24)] ^ Te1[(s2 >> 16) & 0xff] ^ Te2[(s3 >> 8) & 0xff] ^ Te3[(s0) & 0xff] ^
             rk[5];
        t2 = Te0[(s2 >> 24)] ^ Te1[(s3 >> 16) & 0xff] ^ Te2[(s0 >> 8) & 0xff] ^ Te3[(s1) & 0xff] ^
             rk[6];
        t3 = Te0[(s3 >> 24)] ^ Te1[(s0 >> 16) & 0xff] ^ Te2[(s1 >> 8) & 0xff] ^ Te3[(s2) & 0xff] ^
             rk[7];

        rk += 8;
        if (--r == 0) {
            break;
        }

        s0 = Te0[(t0 >> 24)] ^ Te1[(t1 >> 16) & 0xff] ^ Te2[(t2 >> 8) & 0xff] ^ Te3[(t3) & 0xff] ^
             rk[0];
        s1 = Te0[(t1 >> 24)] ^ Te1[(t2 >> 16) & 0xff] ^ Te2[(t3 >> 8) & 0xff] ^ Te3[(t0) & 0xff] ^
             rk[1];
        s2 = Te0[(t2 >> 24)] ^ Te1[(t3 >> 16) & 0xff] ^ Te2[(t0 >> 8) & 0xff] ^ Te3[(t1) & 0xff] ^
             rk[2];
        s3 = Te0[(t3 >> 24)] ^ Te1[(t0 >> 16) & 0xff] ^ Te2[(t1 >> 8) & 0xff] ^ Te3[(t2) & 0xff] ^
             rk[3];
    }
#endif /* ?FULL_UNROLL */
       /*
     * apply last round and
     * map cipher state to byte array block:
     */
    s0 = (Te4[(t0 >> 24)] & 0xff000000) ^ (Te4[(t1 >> 16) & 0xff] & 0x00ff0000) ^
         (Te4[(t2 >> 8) & 0xff] & 0x0000ff00) ^ (Te4[(t3) & 0xff] & 0x000000ff) ^ rk[0];
    PUTU32(ct, s0);
    s1 = (Te4[(t1 >> 24)] & 0xff000000) ^ (Te4[(t2 >> 16) & 0xff] & 0x00ff0000) ^
         (Te4[(t3 >> 8) & 0xff] & 0x0000ff00) ^ (Te4[(t0) & 0xff] & 0x000000ff) ^ rk[1];
    PUTU32(ct + 4, s1);
    s2 = (Te4[(t2 >> 24)] & 0xff000000) ^ (Te4[(t3 >> 16) & 0xff] & 0x00ff0000) ^
         (Te4[(t0 >> 8) & 0xff] & 0x0000ff00) ^ (Te4[(t1) & 0xff] & 0x000000ff) ^ rk[2];
    PUTU32(ct + 8, s2);
    s3 = (Te4[(t3 >> 24)] & 0xff000000) ^ (Te4[(t0 >> 16) & 0xff] & 0x00ff0000) ^
         (Te4[(t1 >> 8) & 0xff] & 0x0000ff00) ^ (Te4[(t2) & 0xff] & 0x000000ff) ^ rk[3];
    PUTU32(ct + 12, s3);
}

void __db_rijndaelDecrypt(
    uint32_t *rk, /* rk[4*(Nr + 1)] */
    int Nr,
    const uint8_t *ct,
    uint8_t *pt)
{
    uint32_t s0, s1, s2, s3, t0, t1, t2, t3;
#ifndef FULL_UNROLL
    int r;
#endif /* ?FULL_UNROLL */

    /*
     * map byte array block to cipher state
     * and add initial round key:
     */
    s0 = GETU32(ct) ^ rk[0];
    s1 = GETU32(ct + 4) ^ rk[1];
    s2 = GETU32(ct + 8) ^ rk[2];
    s3 = GETU32(ct + 12) ^ rk[3];
#ifdef FULL_UNROLL
    /* round 1: */
    t0 = Td0[s0 >> 24] ^ Td1[(s3 >> 16) & 0xff] ^ Td2[(s2 >> 8) & 0xff] ^ Td3[s1 & 0xff] ^ rk[4];
    t1 = Td0[s1 >> 24] ^ Td1[(s0 >> 16) & 0xff] ^ Td2[(s3 >> 8) & 0xff] ^ Td3[s2 & 0xff] ^ rk[5];
    t2 = Td0[s2 >> 24] ^ Td1[(s1 >> 16) & 0xff] ^ Td2[(s0 >> 8) & 0xff] ^ Td3[s3 & 0xff] ^ rk[6];
    t3 = Td0[s3 >> 24] ^ Td1[(s2 >> 16) & 0xff] ^ Td2[(s1 >> 8) & 0xff] ^ Td3[s0 & 0xff] ^ rk[7];
    /* round 2: */
    s0 = Td0[t0 >> 24] ^ Td1[(t3 >> 16) & 0xff] ^ Td2[(t2 >> 8) & 0xff] ^ Td3[t1 & 0xff] ^ rk[8];
    s1 = Td0[t1 >> 24] ^ Td1[(t0 >> 16) & 0xff] ^ Td2[(t3 >> 8) & 0xff] ^ Td3[t2 & 0xff] ^ rk[9];
    s2 = Td0[t2 >> 24] ^ Td1[(t1 >> 16) & 0xff] ^ Td2[(t0 >> 8) & 0xff] ^ Td3[t3 & 0xff] ^ rk[10];
    s3 = Td0[t3 >> 24] ^ Td1[(t2 >> 16) & 0xff] ^ Td2[(t1 >> 8) & 0xff] ^ Td3[t0 & 0xff] ^ rk[11];
    /* round 3: */
    t0 = Td0[s0 >> 24] ^ Td1[(s3 >> 16) & 0xff] ^ Td2[(s2 >> 8) & 0xff] ^ Td3[s1 & 0xff] ^ rk[12];
    t1 = Td0[s1 >> 24] ^ Td1[(s0 >> 16) & 0xff] ^ Td2[(s3 >> 8) & 0xff] ^ Td3[s2 & 0xff] ^ rk[13];
    t2 = Td0[s2 >> 24] ^ Td1[(s1 >> 16) & 0xff] ^ Td2[(s0 >> 8) & 0xff] ^ Td3[s3 & 0xff] ^ rk[14];
    t3 = Td0[s3 >> 24] ^ Td1[(s2 >> 16) & 0xff] ^ Td2[(s1 >> 8) & 0xff] ^ Td3[s0 & 0xff] ^ rk[15];
    /* round 4: */
    s0 = Td0[t0 >> 24] ^ Td1[(t3 >> 16) & 0xff] ^ Td2[(t2 >> 8) & 0xff] ^ Td3[t1 & 0xff] ^ rk[16];
    s1 = Td0[t1 >> 24] ^ Td1[(t0 >> 16) & 0xff] ^ Td2[(t3 >> 8) & 0xff] ^ Td3[t2 & 0xff] ^ rk[17];
    s2 = Td0[t2 >> 24] ^ Td1[(t1 >> 16) & 0xff] ^ Td2[(t0 >> 8) & 0xff] ^ Td3[t3 & 0xff] ^ rk[18];
    s3 = Td0[t3 >> 24] ^ Td1[(t2 >> 16) & 0xff] ^ Td2[(t1 >> 8) & 0xff] ^ Td3[t0 & 0xff] ^ rk[19];
    /* round 5: */
    t0 = Td0[s0 >> 24] ^ Td1[(s3 >> 16) & 0xff] ^ Td2[(s2 >> 8) & 0xff] ^ Td3[s1 & 0xff] ^ rk[20];
    t1 = Td0[s1 >> 24] ^ Td1[(s0 >> 16) & 0xff] ^ Td2[(s3 >> 8) & 0xff] ^ Td3[s2 & 0xff] ^ rk[21];
    t2 = Td0[s2 >> 24] ^ Td1[(s1 >> 16) & 0xff] ^ Td2[(s0 >> 8) & 0xff] ^ Td3[s3 & 0xff] ^ rk[22];
    t3 = Td0[s3 >> 24] ^ Td1[(s2 >> 16) & 0xff] ^ Td2[(s1 >> 8) & 0xff] ^ Td3[s0 & 0xff] ^ rk[23];
    /* round 6: */
    s0 = Td0[t0 >> 24] ^ Td1[(t3 >> 16) & 0xff] ^ Td2[(t2 >> 8) & 0xff] ^ Td3[t1 & 0xff] ^ rk[24];
    s1 = Td0[t1 >> 24] ^ Td1[(t0 >> 16) & 0xff] ^ Td2[(t3 >> 8) & 0xff] ^ Td3[t2 & 0xff] ^ rk[25];
    s2 = Td0[t2 >> 24] ^ Td1[(t1 >> 16) & 0xff] ^ Td2[(t0 >> 8) & 0xff] ^ Td3[t3 & 0xff] ^ rk[26];
    s3 = Td0[t3 >> 24] ^ Td1[(t2 >> 16) & 0xff] ^ Td2[(t1 >> 8) & 0xff] ^ Td3[t0 & 0xff] ^ rk[27];
    /* round 7: */
    t0 = Td0[s0 >> 24] ^ Td1[(s3 >> 16) & 0xff] ^ Td2[(s2 >> 8) & 0xff] ^ Td3[s1 & 0xff] ^ rk[28];
    t1 = Td0[s1 >> 24] ^ Td1[(s0 >> 16) & 0xff] ^ Td2[(s3 >> 8) & 0xff] ^ Td3[s2 & 0xff] ^ rk[29];
    t2 = Td0[s2 >> 24] ^ Td1[(s1 >> 16) & 0xff] ^ Td2[(s0 >> 8) & 0xff] ^ Td3[s3 & 0xff] ^ rk[30];
    t3 = Td0[s3 >> 24] ^ Td1[(s2 >> 16) & 0xff] ^ Td2[(s1 >> 8) & 0xff] ^ Td3[s0 & 0xff] ^ rk[31];
    /* round 8: */
    s0 = Td0[t0 >> 24] ^ Td1[(t3 >> 16) & 0xff] ^ Td2[(t2 >> 8) & 0xff] ^ Td3[t1 & 0xff] ^ rk[32];
    s1 = Td0[t1 >> 24] ^ Td1[(t0 >> 16) & 0xff] ^ Td2[(t3 >> 8) & 0xff] ^ Td3[t2 & 0xff] ^ rk[33];
    s2 = Td0[t2 >> 24] ^ Td1[(t1 >> 16) & 0xff] ^ Td2[(t0 >> 8) & 0xff] ^ Td3[t3 & 0xff] ^ rk[34];
    s3 = Td0[t3 >> 24] ^ Td1[(t2 >> 16) & 0xff] ^ Td2[(t1 >> 8) & 0xff] ^ Td3[t0 & 0xff] ^ rk[35];
    /* round 9: */
    t0 = Td0[s0 >> 24] ^ Td1[(s3 >> 16) & 0xff] ^ Td2[(s2 >> 8) & 0xff] ^ Td3[s1 & 0xff] ^ rk[36];
    t1 = Td0[s1 >> 24] ^ Td1[(s0 >> 16) & 0xff] ^ Td2[(s3 >> 8) & 0xff] ^ Td3[s2 & 0xff] ^ rk[37];
    t2 = Td0[s2 >> 24] ^ Td1[(s1 >> 16) & 0xff] ^ Td2[(s0 >> 8) & 0xff] ^ Td3[s3 & 0xff] ^ rk[38];
    t3 = Td0[s3 >> 24] ^ Td1[(s2 >> 16) & 0xff] ^ Td2[(s1 >> 8) & 0xff] ^ Td3[s0 & 0xff] ^ rk[39];
    if (Nr > 10) {
        /* round 10: */
        s0 = Td0[t0 >> 24] ^ Td1[(t3 >> 16) & 0xff] ^ Td2[(t2 >> 8) & 0xff] ^ Td3[t1 & 0xff] ^
             rk[40];
        s1 = Td0[t1 >> 24] ^ Td1[(t0 >> 16) & 0xff] ^ Td2[(t3 >> 8) & 0xff] ^ Td3[t2 & 0xff] ^
             rk[41];
        s2 = Td0[t2 >> 24] ^ Td1[(t1 >> 16) & 0xff] ^ Td2[(t0 >> 8) & 0xff] ^ Td3[t3 & 0xff] ^
             rk[42];
        s3 = Td0[t3 >> 24] ^ Td1[(t2 >> 16) & 0xff] ^ Td2[(t1 >> 8) & 0xff] ^ Td3[t0 & 0xff] ^
             rk[43];
        /* round 11: */
        t0 = Td0[s0 >> 24] ^ Td1[(s3 >> 16) & 0xff] ^ Td2[(s2 >> 8) & 0xff] ^ Td3[s1 & 0xff] ^
             rk[44];
        t1 = Td0[s1 >> 24] ^ Td1[(s0 >> 16) & 0xff] ^ Td2[(s3 >> 8) & 0xff] ^ Td3[s2 & 0xff] ^
             rk[45];
        t2 = Td0[s2 >> 24] ^ Td1[(s1 >> 16) & 0xff] ^ Td2[(s0 >> 8) & 0xff] ^ Td3[s3 & 0xff] ^
             rk[46];
        t3 = Td0[s3 >> 24] ^ Td1[(s2 >> 16) & 0xff] ^ Td2[(s1 >> 8) & 0xff] ^ Td3[s0 & 0xff] ^
             rk[47];
        if (Nr > 12) {
            /* round 12: */
            s0 = Td0[t0 >> 24] ^ Td1[(t3 >> 16) & 0xff] ^ Td2[(t2 >> 8) & 0xff] ^ Td3[t1 & 0xff] ^
                 rk[48];
            s1 = Td0[t1 >> 24] ^ Td1[(t0 >> 16) & 0xff] ^ Td2[(t3 >> 8) & 0xff] ^ Td3[t2 & 0xff] ^
                 rk[49];
            s2 = Td0[t2 >> 24] ^ Td1[(t1 >> 16) & 0xff] ^ Td2[(t0 >> 8) & 0xff] ^ Td3[t3 & 0xff] ^
                 rk[50];
            s3 = Td0[t3 >> 24] ^ Td1[(t2 >> 16) & 0xff] ^ Td2[(t1 >> 8) & 0xff] ^ Td3[t0 & 0xff] ^
                 rk[51];
            /* round 13: */
            t0 = Td0[s0 >> 24] ^ Td1[(s3 >> 16) & 0xff] ^ Td2[(s2 >> 8) & 0xff] ^ Td3[s1 & 0xff] ^
                 rk[52];
            t1 = Td0[s1 >> 24] ^ Td1[(s0 >> 16) & 0xff] ^ Td2[(s3 >> 8) & 0xff] ^ Td3[s2 & 0xff] ^
                 rk[53];
            t2 = Td0[s2 >> 24] ^ Td1[(s1 >> 16) & 0xff] ^ Td2[(s0 >> 8) & 0xff] ^ Td3[s3 & 0xff] ^
                 rk[54];
            t3 = Td0[s3 >> 24] ^ Td1[(s2 >> 16) & 0xff] ^ Td2[(s1 >> 8) & 0xff] ^ Td3[s0 & 0xff] ^
                 rk[55];
        }
    }
    rk += Nr << 2;
#else  /* !FULL_UNROLL */
    /*
     * Nr - 1 full rounds:
     */
    r = Nr >> 1;
    for (;;) {
        t0 = Td0[(s0 >> 24)] ^ Td1[(s3 >> 16) & 0xff] ^ Td2[(s2 >> 8) & 0xff] ^ Td3[(s1) & 0xff] ^
             rk[4];
        t1 = Td0[(s1 >> 24)] ^ Td1[(s0 >> 16) & 0xff] ^ Td2[(s3 >> 8) & 0xff] ^ Td3[(s2) & 0xff] ^
             rk[5];
        t2 = Td0[(s2 >> 24)] ^ Td1[(s1 >> 16) & 0xff] ^ Td2[(s0 >> 8) & 0xff] ^ Td3[(s3) & 0xff] ^
             rk[6];
        t3 = Td0[(s3 >> 24)] ^ Td1[(s2 >> 16) & 0xff] ^ Td2[(s1 >> 8) & 0xff] ^ Td3[(s0) & 0xff] ^
             rk[7];

        rk += 8;
        if (--r == 0) {
            break;
        }

        s0 = Td0[(t0 >> 24)] ^ Td1[(t3 >> 16) & 0xff] ^ Td2[(t2 >> 8) & 0xff] ^ Td3[(t1) & 0xff] ^
             rk[0];
        s1 = Td0[(t1 >> 24)] ^ Td1[(t0 >> 16) & 0xff] ^ Td2[(t3 >> 8) & 0xff] ^ Td3[(t2) & 0xff] ^
             rk[1];
        s2 = Td0[(t2 >> 24)] ^ Td1[(t1 >> 16) & 0xff] ^ Td2[(t0 >> 8) & 0xff] ^ Td3[(t3) & 0xff] ^
             rk[2];
        s3 = Td0[(t3 >> 24)] ^ Td1[(t2 >> 16) & 0xff] ^ Td2[(t1 >> 8) & 0xff] ^ Td3[(t0) & 0xff] ^
             rk[3];
    }
#endif /* ?FULL_UNROLL */
       /*
     * apply last round and
     * map cipher state to byte array block:
     */
    s0 = (Td4[(t0 >> 24)] & 0xff000000) ^ (Td4[(t3 >> 16) & 0xff] & 0x00ff0000) ^
         (Td4[(t2 >> 8) & 0xff] & 0x0000ff00) ^ (Td4[(t1) & 0xff] & 0x000000ff) ^ rk[0];
    PUTU32(pt, s0);
    s1 = (Td4[(t1 >> 24)] & 0xff000000) ^ (Td4[(t0 >> 16) & 0xff] & 0x00ff0000) ^
         (Td4[(t3 >> 8) & 0xff] & 0x0000ff00) ^ (Td4[(t2) & 0xff] & 0x000000ff) ^ rk[1];
    PUTU32(pt + 4, s1);
    s2 = (Td4[(t2 >> 24)] & 0xff000000) ^ (Td4[(t1 >> 16) & 0xff] & 0x00ff0000) ^
         (Td4[(t0 >> 8) & 0xff] & 0x0000ff00) ^ (Td4[(t3) & 0xff] & 0x000000ff) ^ rk[2];
    PUTU32(pt + 8, s2);
    s3 = (Td4[(t3 >> 24)] & 0xff000000) ^ (Td4[(t2 >> 16) & 0xff] & 0x00ff0000) ^
         (Td4[(t1 >> 8) & 0xff] & 0x0000ff00) ^ (Td4[(t0) & 0xff] & 0x000000ff) ^ rk[3];
    PUTU32(pt + 12, s3);
}

#ifdef INTERMEDIATE_VALUE_KAT

void __db_rijndaelEncryptRound(rk, Nr, pt, ct) const uint32_t *rk; /* rk[4*(Nr + 1)] */
int Nr;
uint8_t *block;
int rounds;
{
    int r;
    uint32_t s0, s1, s2, s3, t0, t1, t2, t3;

    /*
     * map byte array block to cipher state
     * and add initial round key:
     */
    s0 = GETU32(block) ^ rk[0];
    s1 = GETU32(block + 4) ^ rk[1];
    s2 = GETU32(block + 8) ^ rk[2];
    s3 = GETU32(block + 12) ^ rk[3];
    rk += 4;

    /*
     * Nr - 1 full rounds:
     */
    for (r = (rounds < Nr ? rounds : Nr - 1); r > 0; r--) {
        t0 = Te0[(s0 >> 24)] ^ Te1[(s1 >> 16) & 0xff] ^ Te2[(s2 >> 8) & 0xff] ^ Te3[(s3) & 0xff] ^
             rk[0];
        t1 = Te0[(s1 >> 24)] ^ Te1[(s2 >> 16) & 0xff] ^ Te2[(s3 >> 8) & 0xff] ^ Te3[(s0) & 0xff] ^
             rk[1];
        t2 = Te0[(s2 >> 24)] ^ Te1[(s3 >> 16) & 0xff] ^ Te2[(s0 >> 8) & 0xff] ^ Te3[(s1) & 0xff] ^
             rk[2];
        t3 = Te0[(s3 >> 24)] ^ Te1[(s0 >> 16) & 0xff] ^ Te2[(s1 >> 8) & 0xff] ^ Te3[(s2) & 0xff] ^
             rk[3];

        s0 = t0;
        s1 = t1;
        s2 = t2;
        s3 = t3;
        rk += 4;
    }

    /*
     * apply last round and
     * map cipher state to byte array block:
     */
    if (rounds == Nr) {
        t0 = (Te4[(s0 >> 24)] & 0xff000000) ^ (Te4[(s1 >> 16) & 0xff] & 0x00ff0000) ^
             (Te4[(s2 >> 8) & 0xff] & 0x0000ff00) ^ (Te4[(s3) & 0xff] & 0x000000ff) ^ rk[0];
        t1 = (Te4[(s1 >> 24)] & 0xff000000) ^ (Te4[(s2 >> 16) & 0xff] & 0x00ff0000) ^
             (Te4[(s3 >> 8) & 0xff] & 0x0000ff00) ^ (Te4[(s0) & 0xff] & 0x000000ff) ^ rk[1];
        t2 = (Te4[(s2 >> 24)] & 0xff000000) ^ (Te4[(s3 >> 16) & 0xff] & 0x00ff0000) ^
             (Te4[(s0 >> 8) & 0xff] & 0x0000ff00) ^ (Te4[(s1) & 0xff] & 0x000000ff) ^ rk[2];
        t3 = (Te4[(s3 >> 24)] & 0xff000000) ^ (Te4[(s0 >> 16) & 0xff] & 0x00ff0000) ^
             (Te4[(s1 >> 8) & 0xff] & 0x0000ff00) ^ (Te4[(s2) & 0xff] & 0x000000ff) ^ rk[3];

        s0 = t0;
        s1 = t1;
        s2 = t2;
        s3 = t3;
    }

    PUTU32(block, s0);
    PUTU32(block + 4, s1);
    PUTU32(block + 8, s2);
    PUTU32(block + 12, s3);
}

void __db_rijndaelDecryptRound(rk, Nr, pt, ct) const uint32_t *rk; /* rk[4*(Nr + 1)] */
int Nr;
uint8_t *block;
int rounds;
{
    int r;
    uint32_t s0, s1, s2, s3, t0, t1, t2, t3;

    /*
     * map byte array block to cipher state
     * and add initial round key:
     */
    s0 = GETU32(block) ^ rk[0];
    s1 = GETU32(block + 4) ^ rk[1];
    s2 = GETU32(block + 8) ^ rk[2];
    s3 = GETU32(block + 12) ^ rk[3];
    rk += 4;

    /*
     * Nr - 1 full rounds:
     */
    for (r = (rounds < Nr ? rounds : Nr) - 1; r > 0; r--) {
        t0 = Td0[(s0 >> 24)] ^ Td1[(s3 >> 16) & 0xff] ^ Td2[(s2 >> 8) & 0xff] ^ Td3[(s1) & 0xff] ^
             rk[0];
        t1 = Td0[(s1 >> 24)] ^ Td1[(s0 >> 16) & 0xff] ^ Td2[(s3 >> 8) & 0xff] ^ Td3[(s2) & 0xff] ^
             rk[1];
        t2 = Td0[(s2 >> 24)] ^ Td1[(s1 >> 16) & 0xff] ^ Td2[(s0 >> 8) & 0xff] ^ Td3[(s3) & 0xff] ^
             rk[2];
        t3 = Td0[(s3 >> 24)] ^ Td1[(s2 >> 16) & 0xff] ^ Td2[(s1 >> 8) & 0xff] ^ Td3[(s0) & 0xff] ^
             rk[3];

        s0 = t0;
        s1 = t1;
        s2 = t2;
        s3 = t3;
        rk += 4;
    }

    /*
     * complete the last round and
     * map cipher state to byte array block:
     */
    t0 = (Td4[(s0 >> 24)] & 0xff000000) ^ (Td4[(s3 >> 16) & 0xff] & 0x00ff0000) ^
         (Td4[(s2 >> 8) & 0xff] & 0x0000ff00) ^ (Td4[(s1) & 0xff] & 0x000000ff);
    t1 = (Td4[(s1 >> 24)] & 0xff000000) ^ (Td4[(s0 >> 16) & 0xff] & 0x00ff0000) ^
         (Td4[(s3 >> 8) & 0xff] & 0x0000ff00) ^ (Td4[(s2) & 0xff] & 0x000000ff);
    t2 = (Td4[(s2 >> 24)] & 0xff000000) ^ (Td4[(s1 >> 16) & 0xff] & 0x00ff0000) ^
         (Td4[(s0 >> 8) & 0xff] & 0x0000ff00) ^ (Td4[(s3) & 0xff] & 0x000000ff);
    t3 = (Td4[(s3 >> 24)] & 0xff000000) ^ (Td4[(s2 >> 16) & 0xff] & 0x00ff0000) ^
         (Td4[(s1 >> 8) & 0xff] & 0x0000ff00) ^ (Td4[(s0) & 0xff] & 0x000000ff);

    if (rounds == Nr) {
        t0 ^= rk[0];
        t1 ^= rk[1];
        t2 ^= rk[2];
        t3 ^= rk[3];
    }

    PUTU32(block, t0);
    PUTU32(block + 4, t1);
    PUTU32(block + 8, t2);
    PUTU32(block + 12, t3);
}

#endif /* INTERMEDIATE_VALUE_KAT */
