#!/bin/sh
# No provisioning material is used by the server-authenticated build tests.
set -eu
exec "$(dirname "$0")/secure-unit.sh" --classic
