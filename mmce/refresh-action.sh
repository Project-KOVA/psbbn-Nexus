#!/bin/sh
# Called only by the explicit MMCE menu action.
library=/opt0/bn/nexus/library
exec > "$library/refresh-last.log" 2>&1 || exit 4
echo "Nexus MMCE refresh v06 started"
if test -e /opt0/bn/nexus/vmc/card-create.txn; then exit 5; fi
"$library/worker" refresh-card > "$library/refresh-card-last.log" 2>&1
status=$?
/bin/cat "$library/refresh-card-last.log"
if test "$status" != 0; then
    if /bin/grep -q 'explicit source enumeration' "$library/refresh-card-last.log"; then exit 3; fi
    exit 4
fi
if /bin/grep -q '"rows":0}' "$library/refresh-card-last.log"; then
    status=2
elif ! /bin/grep -q '"refreshed":true' "$library/refresh-card-last.log"; then
    exit 4
fi
if /bin/grep -q '^[[:space:]]*22[[:space:]][[:space:]]*0[[:space:]]' /proc/partitions; then
    "$library/worker" refresh && "$library/ps1/worker" refresh && /opt0/bn/nexus/refresh-jackets
fi
exit "$status"
