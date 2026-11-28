#!/bin/sh
# Kinext baslatici: program, varliklarini (assets, models) kendi klasorunde arar
cd /opt/kinext || exit 1
exec ./kinext_dashboard "$@"
