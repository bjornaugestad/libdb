#!/bin/sh
# Print the environment structure signature.
# Usage: env_sig_print.sh [SRCDIR]

set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
SRC=$(CDPATH= cd -- "${1:-$HERE/..}" && pwd)
CC=${CC:-cc}

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

cat > "$tmp/main.c" <<'EOC'
#include "db_config.h"
#include "db_int.h"
#include <stdio.h>

int main(void)
{
    printf("0x%08x\n", (unsigned)__env_struct_sig());
    return 0;
}
EOC

$CC -std=gnu17 -D_DEFAULT_SOURCE -D_GNU_SOURCE \
    -pthread -I"$SRC/src" -I"$SRC/src/dbinc" \
    "$tmp/main.c" \
    "$SRC/src/env/env_sig.c" \
    "$SRC/src/hash/hash_func.c" \
    -o "$tmp/sigprint"

"$tmp/sigprint"
