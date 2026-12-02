#!/bin/sh
# The dashboard invokes this only when the user selects Refresh Library.
set -e
exec > /opt0/bn/nexus/library/refresh-last.log 2>&1
/opt0/bn/nexus/library/worker refresh-card
test -r /proc/partitions
if /bin/grep -q '^[[:space:]]*22[[:space:]][[:space:]]*0[[:space:]]' /proc/partitions; then
    /opt0/bn/nexus/library/worker refresh
    /opt0/bn/nexus/library/ps1/worker refresh
    /opt0/bn/nexus/refresh-jackets
fi
