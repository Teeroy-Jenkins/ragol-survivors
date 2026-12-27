#!/bin/bash
# PC balance-test exe (RS_CROWD, RS_BOTPICK, RS_BAL, RS_NODRAW), not shipped: rs_crowd.exe
exec "$(dirname "$0")/build_test.sh" src rs_crowd.exe
