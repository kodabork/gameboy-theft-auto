# story.sh seed choices : the main story in 10 parts, 4 at a time
cd "$(dirname "$0")/../src" && mkdir -p ../build/pp
printf '%s\n' "6 5" "11 5" "16 5" "21 5" "26 5" "31 5" "36 5" "41 5" "46 5" "51 6" | TRACE=${TRACE:-1} xargs -P4 -I{} sh -c 'set -- {}; timeout 100 ../build/play '$1' '$2' main $1 $2 $PICS > ../build/pp/q'$1'_$1.txt 2>&1'
