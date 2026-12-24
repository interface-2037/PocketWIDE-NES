#!/bin/bash
# par.sh N prog args < jobs : runs jobs (one line each) N at a time
N=$1; shift; xargs -P $N -L 1 "$@"
