#!/usr/bin/env python3
# FM1 Sunset Driver - fm1-base's ir_pass, unchanged: IN.ll copied to OUT.ll. It is here only so that the build goes
# through the IR, which its stack check (fm1.toml stack_check) reads; fm1-base: "without changes the round trip makes
# the same code".
import shutil
import sys

shutil.copyfile(sys.argv[1], sys.argv[2])
