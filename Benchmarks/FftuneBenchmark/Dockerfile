FROM archlinux:base

RUN pacman -Syu --noconfirm git gcc cmake ninja pkgconf fftw

# Build and install FFTune, pinned so results are reproducible
RUN git clone https://github.com/fftune/fftune /opt/fftune \
 && git -C /opt/fftune checkout aceedd5 \
 && cmake -S /opt/fftune -B /opt/fftune/build -G Ninja \
      -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_INSTALL_PREFIX=/usr \
      -DCMAKE_INSTALL_LIBDIR=lib \
      -DUSE_SMF=OFF -DUSE_SNDFILE=OFF \
 && cmake --build /opt/fftune/build \
 && cmake --install /opt/fftune/build

WORKDIR /opt/bench
COPY fftune_benchmark.cpp .
RUN g++ -std=c++20 -O2 -DNDEBUG -DHAS_FFTW3F fftune_benchmark.cpp \
    $(pkg-config --cflags --libs fftune) -o fftune_benchmark

ENTRYPOINT ["/opt/bench/fftune_benchmark"]
