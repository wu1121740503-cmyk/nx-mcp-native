"""Compatibility command for the NX2612 observable-step acceptance test."""
import argparse
import os
from pathlib import Path
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--case", default="all", choices=["all", "steps"])
    parser.add_argument("--idempotency", type=int, default=3)
    parser.add_argument("--nx-base")
    parser.add_argument("--workspace")
    options = parser.parse_args()
    print("Running observable-step regression. Three-input-repeat skill verification remains pending.", flush=True)
    environment = os.environ.copy()
    if options.nx_base:
        environment["NX_MCP_NX_BASE"] = options.nx_base
    if options.workspace:
        environment["NX_MCP_WORKSPACE"] = options.workspace
    runner = Path(__file__).with_name("run_live_step_check.py")
    return subprocess.run([sys.executable, "-B", str(runner), "--run"], env=environment).returncode


if __name__ == "__main__":
    raise SystemExit(main())
