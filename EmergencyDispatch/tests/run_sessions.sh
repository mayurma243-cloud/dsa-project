#!/bin/sh
# Runs each scripted menu session and saves output to tests/<name>.out
cd "$(dirname "$0")/.." || exit 1
rm -f tests/saved_state.txt
./dispatch    < tests/session_normal.txt   > tests/session_normal.out   2>&1; echo "normal   exit=$?"
./dispatch 3  < tests/session_boundary.txt > tests/session_boundary.out 2>&1; echo "boundary exit=$?"
./dispatch    < tests/session_invalid.txt  > tests/session_invalid.out  2>&1; echo "invalid  exit=$?"
./dispatch 0  > tests/bad_capacity.out 2>&1;  echo "capacity 0   exit=$? (expected 1)"
./dispatch xyz > tests/bad_capacity2.out 2>&1; echo "capacity xyz exit=$? (expected 1)"
./dispatch < /dev/null > tests/empty_input.out 2>&1; echo "empty stdin  exit=$?"
