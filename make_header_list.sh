(
    set -o pipefail
    export LC_ALL=C

    git ls-files 'src/*.h' |
        ctags --options=NONE \
            --language-force=C \
            --kinds-C=+px \
            -f - -L - |
        awk -F '\t' '
            $1 ~ /^[a-zA-Z_][a-zA-Z_0-9]*$/ {
                sub(/^src\//, "", $2)
                print $2 "\t" $1
            }
        ' |
        sort -u |
        awk -F '\t' '
            $1 != prev {
                print $1
                prev = $1
            }
            { print "\t" $2 }
        '
) > find_unused_headers.conf

