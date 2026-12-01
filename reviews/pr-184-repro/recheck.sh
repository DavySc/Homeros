# second pass on PR 184's head 17f67962 (its Makefile is Makefile.fix, byte for byte):
# the 5 alternating plant-like timings, a fuzz-object header probe, then every 4th plant of the first sample
S=$S
export PATH=/home/claude/Homeros/tools-env/bin:$PATH
cp $S/Makefile.pr $S/Makefile.pr1
cp $S/Makefile.fix $S/Makefile.pr
bash $S/time.sh > $S/time2.log 2>&1
# w8 was built with Makefile.fix (san and fuzz objects): a touched header must rebuild objects of both sets
cd $S/w8
touch include/text.h
echo "san objects to rebuild after touching include/text.h: $(make -n -s $(make -s --eval 'p: ; @echo $(call o,san,$(SRCS))' p) | grep -c -- ' -c ')" > $S/probe2.log
echo "fuzz objects to rebuild after touching include/text.h: $(make -n -s $(make -s --eval 'p: ; @echo $(call o,fuzz,$(SRCS))' p) | grep -c -- ' -c ')" >> $S/probe2.log
cd $S/w3
cp $S/Makefile.fix Makefile
awk 'NR % 4 == 1' tests/plants/sample.txt > $S/sample2.txt
mv tests/plants/sample.txt tests/plants/sample.txt.off
cp $S/sample2.txt tests/plants/sample2.txt
t0=$(date +%s)
bash tools/planted.sh > $S/plants2.log 2>&1
echo "plants rc=$? $(( $(date +%s) - t0 )) s" >> $S/plants2.log
