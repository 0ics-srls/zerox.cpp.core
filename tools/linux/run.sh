#!/usr/bin/env bash
# The Linux toolchain of the library in Docker (tools/linux/Dockerfile): builds the image quietly, then runs
# the command it was given in the repository folder. The build tree lives in the volume zerox-cpp-core-linux-build
# mounted at /src/build, so the host's build/ is never touched.
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repository="$(cd "${script_dir}/../.." && pwd)"

docker build -q -t zerox-cpp-core-linux -f "${script_dir}/Dockerfile" "${script_dir}" >/dev/null
docker run --rm \
    -v "${repository}:/src" \
    -v zerox-cpp-core-linux-build:/src/build \
    -w /src \
    zerox-cpp-core-linux \
    "$@"