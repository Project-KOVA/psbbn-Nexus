#!/bin/sh
# Started in the dashboard's asynchronous scan child.
library=/opt0/bn/nexus/library
test -e /opt0/bn/nexus/vmc/card-create.txn && exit 5
output=$(LD_PRELOAD="$library/card-scan-io.so" "$library/worker" refresh-card 2>&1)
status=$?
(printf 'v13 worker exit %s\n%s\n' "$status" "$output" > "$library/refresh-last.log") 2>/dev/null
if test "$status" -ne 0; then
    case "$output" in
        *'explicit source enumeration'*) exit 3 ;;
        *'database open'*) exit 20 ;;
        *'stopped at publication'*) exit 21 ;;
        *'saved catalog'*|*'catalog encoding'*|*'retired catalog identities'*) exit 23 ;;
    esac
    test "$status" -ge 126 && exit 19
    exit 24
fi
case "$output" in
    *'"refreshed":true,'*'"rows":0}'*) status=2 ;;
    *'"refreshed":true,'*'"rows":'[1-9]*'}'*) status=0 ;;
    *) exit 24 ;;
esac
if /bin/grep -q '^[[:space:]]*22[[:space:]][[:space:]]*0[[:space:]]' /proc/partitions; then
    "$library/worker" refresh && "$library/ps1/worker" refresh && /opt0/bn/nexus/refresh-jackets
fi
exit "$status"
