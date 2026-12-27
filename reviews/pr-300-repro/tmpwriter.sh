#!/bin/bash
# another program writing in /tmp, as any build or editor does
while :; do echo x > /tmp/review-noise.$$; done
