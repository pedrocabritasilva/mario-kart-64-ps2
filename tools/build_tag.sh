#!/usr/bin/env sh
# Commit-hash version tag resolver (used by Makefile, ISO naming,
# boot stamp, Select menu version label, and crash diagnostic screen).
set -eu

git rev-parse --short HEAD 2>/dev/null || echo "dev"
