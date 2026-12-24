# $1 bin $2 file $3 start $4 seconds
s=$3; end=$((SECONDS+$4))
while [ $SECONDS -lt $end ]; do
 timeout $((end-SECONDS+1)) ./$1 $2 $s 100000000 4400 9>seed.$3 >out.$3 2>err.$3; rc=$?
 n=$(tr -d '\0' <seed.$3); 
 [ $rc = 124 ] && break
 echo "seed $n rc $rc: $(grep -m1 -E 'ERROR|runtime error|Assert' err.$3) $(grep -m3 -E '^ +#[0-9]' err.$3 | tr '\n' ' ')"; s=$((n+1)); done; echo "last $n"; tail -c 300 out.$3|tail -2
