#!/bin/sh
# Run the cross-compiled firmware in Renode and check its behaviour.
# RENODE=/path/to/renode ELF=/path/to/CompAnalyzer.elf ./run.sh [soak minutes]
# GROUPS_TO_RUN="charger soak" selects some of the groups. They are independent
# and run at the same time. LOGS=/some/folder keeps the Renode logs.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
: "${RENODE:=renode}"
: "${ELF:=$here/../../../build/firmware/CompAnalyzer.elf}"
: "${GROUPS_TO_RUN:=start capacitance frequency charger discharge soak fault-load-hang fault-load-hard fault-charger-hang fault-charger-hard}"
minutes=${1:-1}
elf=$(cd "$(dirname "$ELF")" && pwd)/$(basename "$ELF")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
logs=${LOGS:-$work}

for group in $GROUPS_TO_RUN; do
	cat > "$work/$group.resc" <<EOF
logFile @$logs/$group.log
logLevel 3
logLevel 1 file
include @$here/models.cs
mach create "stm32f407"
machine LoadPlatformDescription @$here/stock.repl
machine LoadPlatformDescription @$here/bench.repl
sysbus LoadELF @$elf
include @$here/check.py
run_checks "$group" $minutes
quit
EOF
	"$RENODE" --disable-xwt --console --plain "$work/$group.resc" \
			</dev/null >"$work/$group.out" 2>&1 &
done
wait

failed=0
for group in $GROUPS_TO_RUN; do
	echo "######## $group"
	grep -aE "^(ok|FAIL|==|RESULT)|[Ee]rror" "$work/$group.out" || true
	# An access outside the memory map means a wrong address in the firmware.
	if grep -a "non existing peripheral" "$logs/$group.log" | head -5 | grep .; then
		echo "FAIL  access to an address without a peripheral"
		failed=1
	fi
	grep -aq "^RESULT: 0 failed" "$work/$group.out" || failed=1
done
[ $failed = 0 ] && echo "ALL GROUPS PASSED" || echo "SOME CHECKS FAILED"
exit $failed
