#!/bin/sh
set -eu
cd -P "$(dirname "$0")"
exec python3 -B ./manage.py uninstall "$@"
