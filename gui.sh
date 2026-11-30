#!/bin/bash
gcc -Wall -Wextra gui.c -o gui $(pkg-config --cflags --libs gtk4) -lsqlite3 && ./gui