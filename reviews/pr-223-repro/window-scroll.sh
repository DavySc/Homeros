export XDG_RUNTIME_DIR=/tmp/rv/xdg WAYLAND_DISPLAY=wayland-1
K=$(printf "j%.0s" $(seq 100))
good=0
for i in 1 2 3 4 5 6 7 8; do
  timeout 12 /home/claude/Homeros/build/wl/bench /tmp/rv/f.c 100 > out.$i 2>&1 &
  sleep 1.5
  p=$(pgrep -n -x bench)
  wtype -d 50 $K
  sleep 0.2
  rss=$(awk '/VmRSS/{print $2}' /proc/$p/status)
  wait
  echo "run $i: $(cat out.$i); RSS $rss kB"
  [ -s out.$i ] && good=$((good+1)); [ $good = 5 ] && break
done
