# CRC64 password search tasks

Each executable accepts a CRC64/ECMA-182 checksum in hexadecimal and optional
search parameters:

```sh
cmake -S . -B build
cmake --build build
./build/brute/task-0-brute 48d2f572eeb5e62b
./build/std-thread/task-4-std-thread 48d2f572eeb5e62b \
  --workers 8 --alphabet 0123456789 --length 7
```

The defaults are four workers and seven-character passwords using `0-9A-Za-z`.
The example checksum belongs to `0000000`. The password length is limited to
64 characters, alphabet symbols must be unique, and the complete search space
must fit in `uint64_t`.

| Task | Executable | Platform |
| --- | --- | --- |
| 0 brute force | `task-0-brute` | Any C++23 compiler |
| 1 OpenMP | `task-1-omp` | OpenMP |
| 2 CreateThread | `task-2-create-thread` | Windows |
| 3 pthread | `task-3-pthread` | POSIX |
| 4 std::thread | `task-4-std-thread` | Any C++23 compiler |
| 5 CreateProcess + 5i CreateSemaphore | `task-5-create-process` | Windows |
| 6 fork + 6h process-shared mutex | `task-6-fork` | POSIX |
| 7 MPI point-to-point | `task-7-mpi-point` | MPI |
| 8 MPI collective | `task-8-mpi-collective` | MPI |
| 9 CUDA | `cuda-crc64-bruteforce` | CUDA toolkit and GPU |

MPI takes its worker count from `mpirun -n`:

```sh
mpirun -n 4 ./build/mpi-point/task-7-mpi-point 48d2f572eeb5e62b
mpirun -n 8 ./build/mpi-collective/task-8-mpi-collective 48d2f572eeb5e62b
```

CUDA is disabled by default. The GeForce 940MX build uses CUDA 12.8, GCC 14 and
compute capability 5.0:

```sh
cmake -S . -B build -DBUILD_CUDA=ON -DCMAKE_CUDA_ARCHITECTURES=50 \
  -DCMAKE_CXX_COMPILER=/usr/bin/g++-14 \
  -DCMAKE_CUDA_HOST_COMPILER=/usr/bin/g++-14
cmake --build build --target cuda-crc64-bruteforce
```

On Linux, Windows-only targets are excluded.
