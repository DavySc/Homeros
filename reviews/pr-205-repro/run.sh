run () 
{ 
    rm -rf /tmp/rv/p2 /tmp/rv/state;
    cp -r /tmp/rv/proj /tmp/rv/p2;
    rm -f /tmp/rv/fake.log /tmp/rv/ed.err;
    tmux kill-session -t rv 2> /dev/null;
    cd /tmp/rv/p2;
    tmux new-session -d -s rv -x 100 -y 30 "$1 PATH=/tmp/rv/fake:\$PATH ASAN_OPTIONS=detect_leaks=0 XDG_STATE_HOME=/tmp/rv/state ${ED:-/home/claude/pr205/build/san/homeros} $2 2>/tmp/rv/ed.err; echo EXIT \$? >> /tmp/rv/ed.err; sleep 100";
    sleep 2
}
