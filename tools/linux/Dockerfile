# The Linux toolchain of zerox.cpp.core: Ubuntu 24.04, clang 23 with libstdc++ 14, clang-tidy 23 (the version of
# macOS's Homebrew clang-tidy: the same findings on both systems), the sanitizers' runtime, CMake, Ninja.
FROM ubuntu:24.04
ARG LLVM=23
RUN apt-get update \
 && apt-get install -y --no-install-recommends ca-certificates curl gnupg git ninja-build python3 python3-pip g++-14 \
 && curl -fsSL https://apt.llvm.org/llvm-snapshot.gpg.key | gpg --dearmor -o /usr/share/keyrings/llvm.gpg \
 && echo "deb [signed-by=/usr/share/keyrings/llvm.gpg] http://apt.llvm.org/noble/ llvm-toolchain-noble-${LLVM} main" \
      > /etc/apt/sources.list.d/llvm.list \
 && apt-get update \
 && apt-get install -y --no-install-recommends clang-${LLVM} clang-tidy-${LLVM} libclang-rt-${LLVM}-dev \
 && ln -sf /usr/bin/clang-${LLVM} /usr/local/bin/clang && ln -sf /usr/bin/clang++-${LLVM} /usr/local/bin/clang++ \
 && ln -sf /usr/bin/clang-tidy-${LLVM} /usr/local/bin/clang-tidy \
 && pip3 install --no-cache-dir --break-system-packages "cmake>=3.31,<4.5" \
 && apt-get clean && rm -rf /var/lib/apt/lists/*
ENV CC=clang CXX=clang++
WORKDIR /src
