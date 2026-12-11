#!/bin/bash
gcc server.c -o server || exit 1
(sleep 1; xdg-open http://localhost:8080 2>/dev/null || open http://localhost:8080 2>/dev/null) &
./server
