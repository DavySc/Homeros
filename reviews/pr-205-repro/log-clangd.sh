#!/bin/bash
echo "ARGS $*" >> /tmp/rv/clangd.args
tee -a /tmp/rv/clangd.in | /usr/bin/clangd "$@" 2>>/tmp/rv/clangd.err | tee -a /tmp/rv/clangd.out
