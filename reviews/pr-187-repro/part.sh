# planted.sh's own selection line, for every shard of n: together they give each plant once
n=$1; all=$(mktemp); got=$(mktemp)
cat tests/plants/*.txt | grep -v -e "^#" -e "^$" | awk '{print NR": "$0}' > $all
for ((k=0;k<n;k++)); do cat tests/plants/*.txt | grep -v -e "^#" -e "^$" | awk -v k=$k -v n=$n '(NR - 1) % n == k {print NR": "$0}'; done | sort -n > $got
for ((k=0;k<n;k++)); do cat tests/plants/*.txt | grep -v -e "^#" -e "^$" | awk -v k=$k -v n=$n '(NR - 1) % n == k' | wc -l; done | sort -n | uniq -c
sort -n $all | cmp - $got && echo "partition ok: $(wc -l < $all) plants in $n shards"
