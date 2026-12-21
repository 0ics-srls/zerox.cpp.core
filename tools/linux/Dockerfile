# The Linux toolchain of zerox.cpp.core: Ubuntu 24.04, clang 21 with libstdc++ 14, clang-tidy 21, CMake, Ninja.
FROM ubuntu:24.04
ARG LLVM=21
RUN apt-get update \
 && apt-get install -y --no-install-recommends ca-certificates curl gnupg lsb-release software-properties-common \
      git ninja-build python3 python3-pip g++-14 \
 && curl -fsSL https://apt.llvm.org/llvm.sh -o /tmp/llvm.sh && bash /tmp/llvm.sh ${LLVM} \
 && apt-get install -y --no-install-recommends clang-tidy-${LLVM} \
 && ln -sf /usr/bin/clang-${LLVM} /usr/local/bin/clang && ln -sf /usr/bin/clang++-${LLVM} /usr/local/bin/clang++ \
 && ln -sf /usr/bin/clang-tidy-${LLVM} /usr/local/bin/clang-tidy \
 && pip3 install --break-system-packages "cmake>=3.31,<4.5" \
 && rm -rf /var/lib/apt/lists/* /tmp/llvm.sh
ENV CC=clang CXX=clang++
WORKDIR /src
