#!/usr/bin/env python3
# Copyright (c) 2026-present Samsung Electronics Co., Ltd.
# SPDX-License-Identifier: Apache-2.0

"""Reject C++ TLS destructor registration in an unloadable ELF library."""

import argparse
import re
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", help="path to the built LWE impl DSO")
    library = parser.parse_args().library
    symbols = subprocess.check_output(
        ["readelf", "--wide", "--dyn-syms", library], text=True)
    registration = re.compile(r"\b__cxa_thread_atexit(?:_impl)?(?:@|\s|$)")
    matches = [line.strip() for line in symbols.splitlines()
               if registration.search(line)]
    if matches:
        print(f"{library} registers TLS destructors that can prevent dlclose "
              "from unmapping it on a surviving host thread", file=sys.stderr)
        print(*matches, sep="\n", file=sys.stderr)
        return 1
    print(f"{library} has no C++ TLS destructor symbols")
    return 0


if __name__ == "__main__":
    sys.exit(main())
