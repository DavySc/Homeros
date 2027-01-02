set -e
d=$(mktemp -d); cd $d; printf 'one\n' > a.txt
export XDG_STATE_HOME=$d/st XDG_CONFIG_HOME=$d/cf XDG_DATA_HOME=$d/da
cat > s.vim <<'V'
normal A two
w
sleep 1100m
call writefile(["zero","outer"], "a.txt")
checktime
sleep 200m
echo getline(1,"$")
undo
echo getline(1,"$")
redo
qa
V
nvim --headless -u NONE --cmd 'set undofile autoread noswapfile' a.txt -S s.vim 2>&1 | tail -3
echo; echo "-- restart"
cat > t.vim <<'V'
echo getline(1,"$")
silent! undo
echo getline(1,"$")
echo undotree().seq_last
qa!
V
nvim --headless -u NONE --cmd 'set undofile noswapfile' a.txt -S t.vim 2>&1 | tail -4
