FROM docker.io/library/python@sha256:d1f53c761efb83cc3c238a8ee02e85384c7482f2b282fcbc817e5a38e3d55cd7 AS build
ENV PIP_DISABLE_PIP_VERSION_CHECK=1 PYTHONDONTWRITEBYTECODE=1
WORKDIR /build
COPY search.cpp runtime.lock ./
COPY wheelhouse/ wheelhouse/
RUN g++ -std=c++17 -fPIC -shared -O3 -Wall -Wextra -Werror -fno-fast-math -ffp-contract=off search.cpp -o search.so
RUN python -m pip install --no-index --no-cache-dir --no-compile --require-hashes \
        --only-binary=:all: --no-deps --find-links=wheelhouse --target=/runtime -r runtime.lock \
 && python -m pip install --no-index --no-cache-dir --no-compile --no-deps \
        --target=/runtime wheelhouse/passage-1.0.0-py3-none-any.whl

FROM docker.io/library/python@sha256:44cf1793efa7c7a476bb0f2cff81443f4a072c90c1cb127e2924933daa3e8c64
ENV PYTHONDONTWRITEBYTECODE=1 PYTHONUNBUFFERED=1 PYTHONPATH=/opt/runtime:/candidate
ENV OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1 MKL_NUM_THREADS=1 NUMBA_NUM_THREADS=1
ENV NUMBA_CACHE_DIR=/tmp/numba-cache MPLCONFIGDIR=/tmp/matplotlib
COPY --from=build /runtime/ /opt/runtime/
COPY --from=build /build/search.so /opt/shell-search/search.so
RUN python -c "import ctypes, passage_eval.campaign.candidate.worker; ctypes.CDLL('/opt/shell-search/search.so')"
WORKDIR /candidate
ENTRYPOINT ["python", "-m", "passage_eval.campaign.candidate.worker"]
CMD ["--manifest", "/candidate/candidate.json", "--inputs", "/inputs/scenes.npz", "--output", "/output", "--device", "cpu"]
