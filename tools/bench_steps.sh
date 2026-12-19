#!/usr/bin/env bash
# Rebuild every v2 step from its own commit and benchmark all of them back-to-back,
# alternating (v1, A, B, C, D, final, v1, A, ...), so every version sees the
# same laptop conditions. Each bench binary does 5 runs of 1M ops; 3 rounds -> 15 runs each.
# Usage (from the repo folder):  bash tools/bench_steps.sh [rounds]
set -e

ROUNDS=${1:-3}
REPO=$(pwd)
WORK=/tmp/ob-steps
BINS=$WORK/bins
mkdir -p "$BINS"
git -C "$REPO" worktree prune      # forget old step folders if /tmp was cleared

# name  commit   target
# (step 0, commit d94b9a5, was only a copy of v1 and its commit is missing the src/v2 files,
#  so it is not rebuilt: its speed is v1's.)
STEPS="A:f813958:bench_v2 B:54f608d:bench_v2 C:7fe8616:bench_v2 D:ed17e53:bench_v2"

echo "== building each step from its commit (in $WORK) =="
for entry in $STEPS; do
    name=${entry%%:*}; rest=${entry#*:}; commit=${rest%%:*}; target=${rest#*:}
    dir=$WORK/$name
    if [ ! -d "$dir" ]; then
        git -C "$REPO" worktree add --detach "$dir" "$commit" > /dev/null 2>&1
    fi
    cmake -S "$dir" -B "$dir/build" > /dev/null
    cmake --build "$dir/build" --target "$target" > /dev/null
    cp "$dir/build/$target" "$BINS/$name"
    echo "  $name ($commit) built"
done

# v1 and the final v2 come from the current checkout
cmake -S "$REPO" -B "$REPO/build" > /dev/null
cmake --build "$REPO/build" --target bench bench_v2 > /dev/null
cp "$REPO/build/bench" "$BINS/v1"
cp "$REPO/build/bench_v2" "$BINS/final"
echo "  v1 and final (current checkout: $(git -C "$REPO" log --oneline -1 | cut -c1-7)) built"

ORDER="v1 A B C D final"
rm -f "$WORK"/*.txt

echo "== running $ROUNDS rounds, alternating =="
for r in $(seq 1 "$ROUNDS"); do
    for name in $ORDER; do
        # keep only the ns/op number from each "run N: ... (xx ns/op) ..." line
        "$BINS/$name" | sed -n 's/.*(\([0-9.]*\) ns\/op).*/\1/p' >> "$WORK/$name.txt"
    done
    echo "  round $r done"
done

echo
echo "| Version | What changed | Median ns/op | Fastest ns/op | vs v1 (median) |"
echo "| --- | --- | --- | --- | --- |"
V1MED=$(sort -n "$WORK/v1.txt" | awk '{a[NR]=$1} END {print (NR%2) ? a[(NR+1)/2] : (a[NR/2]+a[NR/2+1])/2}')
for name in $ORDER; do
    case $name in
        v1)    what="std::map + std::list + unordered_map" ;;
        A)     what="+ reuse the trades vector" ;;
        B)     what="+ order pool, index-linked queues" ;;
        C)     what="+ flat price arrays, tracked best bid/ask" ;;
        D)     what="+ id -> slot vector instead of unordered_map" ;;
        final) what="+ pre-filled id vector (page-fault fix)" ;;
    esac
    med=$(sort -n "$WORK/$name.txt" | awk '{a[NR]=$1} END {print (NR%2) ? a[(NR+1)/2] : (a[NR/2]+a[NR/2+1])/2}')
    fast=$(sort -n "$WORK/$name.txt" | head -1)
    n=$(wc -l < "$WORK/$name.txt")
    speedup=$(awk -v a="$V1MED" -v b="$med" 'BEGIN {printf "%.2fx", a / b}')
    printf "| %s | %s | %.1f | %.1f | %s |\n" "$name" "$what" "$med" "$fast" "$speedup"
done
echo
echo "(each version: $n runs of 1M ops; raw numbers in $WORK/<name>.txt)"