# Памятка по задачам CRC64

## Вариант задания

- Номер группы `A = 544`.
- Номер в группе `B = 10`.
- `X = A + B = 554`.
- `M = X % 7 + 3 = 4` — количество работников по умолчанию.
- `X % 3 = 2` — пароль состоит из семи символов: цифр, больших и маленьких латинских букв.
- Хеш-функция: CRC-64/ECMA-182.
- Дополнительные задания: `5i CreateSemaphore` и `6h pthread_mutexattr_setpshared`.

Параметры варианта используются как значения по умолчанию:

```text
workers = 4
alphabet = 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz
length = 7
```

## Сборка и запуск

### Linux

```sh
cmake -S . -B build
cmake --build build -j
```

Пример запуска:

```sh
./build/std-thread/task-4-std-thread 48d2f572eeb5e62b
./build/std-thread/task-4-std-thread 347d5e14dbda1bb2 --workers 2 --alphabet ab --length 3
```

### Windows

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Windows исполняемые файлы находятся в каталогах `win-thread` и `win-process`. При многоконфигурационной сборке Visual Studio внутри каталога цели обычно появляется дополнительный каталог `Release` или `Debug`.

### MPI

Число MPI процессов задаёт `mpirun`, поэтому опции `--workers` у MPI задач нет:

```sh
mpirun -n 4 ./build/mpi-point/task-7-mpi-point 48d2f572eeb5e62b
mpirun -n 4 ./build/mpi-collective/task-8-mpi-collective 48d2f572eeb5e62b
```

### CUDA

```sh
cmake -S . -B build-cuda \
  -DBUILD_CUDA=ON \
  -DCMAKE_CUDA_ARCHITECTURES=50 \
  -DCMAKE_CXX_COMPILER=/usr/bin/g++-14 \
  -DCMAKE_CUDA_HOST_COMPILER=/usr/bin/g++-14
cmake --build build-cuda --target cuda-crc64-bruteforce
```

## Генератор CRC64

`hash-gen` вычисляет CRC64 для переданной строки:

```sh
./build/hash-gen/hash-gen 9999999
```

Результат всегда печатается как 16 шестнадцатеричных цифр:

```text
9ac4637bd7090e50
```

Основные действия:

1. `ProgramOptionParser` получает строку как позиционный аргумент.
2. `crc64::Crc64::make()` создаёт объект с таблицей CRC64.
3. `crc.compute(password.data(), password.size())` вычисляет контрольную сумму.

## Общая архитектура поиска

### Разбор аргументов

Каждая задача явно создаёт список доступных опций через `ProgramOptionParser`:

```cpp
search::Config config = {};
ProgramOptionParser parser(
    {
        {"-workers", intCallback(config.workerCount)},
        {"-alphabet", stringCallback(config.alphabet)},
        {"-length", intCallback(config.passwordLength)},
    },
    search::targetCallback(config)
);
parser.parse(argc, (const char**)argv);
search::validate(config);
```

В командной строке эти опции записываются с двумя дефисами: `--workers`, `--alphabet`, `--length`. Парсер удаляет первый дефис, поэтому внутри таблицы хранится имя вида `-workers`.

`search::Config` содержит:

- `target` — искомая CRC64;
- `workerCount` — количество потоков, процессов или CUDA блоков;
- `passwordLength` — длина пароля;
- `alphabet` — допустимые символы;
- `searchSpace` — количество всех комбинаций;
- `targetProvided` — был ли передан позиционный аргумент CRC64.

Функция `search::validate` проверяет параметры и вычисляет:

```text
searchSpace = alphabet.size() ^ passwordLength
```

Перед умножением выполняется проверка переполнения `uint64_t` через `std::numeric_limits<uint64_t>::max()`.

### Представление пароля числом

Каждый пароль соответствует индексу от `0` до `searchSpace - 1`. Индекс переводится в пароль как число в системе счисления с основанием `alphabet.size()`:

```cpp
uint64_t value = i;
for (int32_t j = config.passwordLength; j > 0; j--) {
    password[j - 1] = config.alphabet[value % config.alphabet.size()];
    value /= config.alphabet.size();
}
```

Последний символ меняется быстрее первого. Для алфавита `ab` и длины `3` порядок такой:

```text
aaa, aab, aba, abb, baa, bab, bba, bbb
```

### Разделение диапазона

Работник с номером `worker` получает полуинтервал `[begin, end)`:

```cpp
begin = searchSpace * worker / workerCount;
end = searchSpace * (worker + 1) / workerCount;
```

Такая формула:

- покрывает весь диапазон;
- не создаёт пересечений;
- корректно распределяет остаток, если количество комбинаций не делится на количество работников.

### CRC-64/ECMA-182

Используются параметры:

```text
polynomial = 0x42F0E1EBA9EA3693
initial value = 0
xorout = 0
```

`Crc64::make()` один раз создаёт таблицу из 256 элементов. `Crc64::compute()` для каждого символа выполняет одно обращение к таблице вместо восьми отдельных шагов по битам.

Аргументы `compute`:

```cpp
crc.compute(password.data(), password.size())
```

- `password.data()` — указатель на первый символ пароля;
- `password.size()` — количество символов, которые должны участвовать в CRC.

Методы помечаются `__host__ __device__` при компиляции NVCC. Поэтому одна реализация CRC работает на CPU и GPU.

### Остановка остальных работников

Постоянная `stopCheckInterval = 4096` уменьшает расходы на синхронизацию. Работник проверяет общий флаг остановки не на каждом пароле, а раз в 4096 итераций. Из-за этого после нахождения результата другие работники могут проверить ещё несколько тысяч комбинаций, но синхронизация меньше тормозит основной цикл.

## Задача 1 — OpenMP

Файл: `omp/main.cpp`.

Основные функции и директивы:

- `omp_set_dynamic(0)` запрещает OpenMP самовольно уменьшать число потоков;
- `#pragma omp parallel num_threads(...)` создаёт параллельную область;
- `omp_get_num_threads()` возвращает фактическое число потоков;
- `omp_get_thread_num()` возвращает номер текущего потока;
- `#pragma omp atomic read/write` синхронизирует доступ к простому флагу;
- `#pragma omp critical` разрешает только одному потоку записать результат.

Каждый поток использует свой номер как `worker` и получает отдельный диапазон. Проверка `omp_get_num_threads()` реализует дополнительное требование о правильном числе потоков.

В директиве

```cpp
#pragma omp parallel num_threads(config.workerCount)
```

`parallel` создаёт параллельную область, а `num_threads(...)` запрашивает конкретное количество потоков для этой области.

Почему нужны разные механизмы:

- для `stop` достаточно атомарного чтения и записи;
- `std::optional` изменяется несколькими операциями, поэтому запись результата находится в `critical`.

## Задача 2 — WinAPI CreateThread

Файл: `win-thread/main.cpp`.

Основные WinAPI функции:

- `CreateThread` создаёт поток;
- `WaitForMultipleObjects` ждёт завершения всех потоков;
- `CloseHandle` освобождает kernel handle;
- `CreateEvent` создаёт общий сигнал остановки;
- `SetEvent` переводит event в сигнальное состояние;
- `WaitForSingleObject(event, 0)` без ожидания проверяет event;
- `InitializeCriticalSection`, `EnterCriticalSection`, `LeaveCriticalSection`, `DeleteCriticalSection` защищают результат.

`Worker` передаёт потоку указатели на конфигурацию, CRC, event, critical section и результат. Event создан как manual reset event, поэтому после `SetEvent` его видят все потоки.

### Аргументы WinAPI функций

```cpp
CreateThread(nullptr, 0, runWorker, &workers[i], 0, nullptr)
```

1. `nullptr` — стандартные атрибуты безопасности.
2. `0` — стандартный размер стека.
3. `runWorker` — функция, с которой начинает работу поток.
4. `&workers[i]` — пользовательский аргумент функции потока.
5. `0` — поток запускается сразу, без `CREATE_SUSPENDED`.
6. `nullptr` — идентификатор потока отдельно сохранять не требуется.

```cpp
CreateEventA(nullptr, TRUE, FALSE, nullptr)
```

1. `nullptr` — стандартные атрибуты безопасности.
2. `TRUE` — manual reset event: после срабатывания остаётся сигнальным.
3. `FALSE` — начальное состояние несигнальное.
4. `nullptr` — event не имеет имени и используется только внутри процесса.

```cpp
WaitForMultipleObjects((DWORD)handles.size(), handles.data(), TRUE, INFINITE)
```

1. Количество handles.
2. Указатель на массив handles.
3. `TRUE` — ждать завершения всех объектов; `FALSE` означало бы ждать любой один.
4. `INFINITE` — тайм-аут отсутствует.

Что надо знать:

- потоки одного процесса видят общую память;
- event подходит для рассылки сигнала «остановиться»;
- critical section работает только между потоками одного процесса и обычно легче kernel mutex.

## Задача 3 — pthread

Файл: `pthread/main.cpp`.

Основные функции:

- `pthread_create` создаёт поток;
- `pthread_join` ждёт его завершения;
- `pthread_mutex_init` и `pthread_mutex_destroy` управляют mutex;
- `pthread_mutex_lock` и `pthread_mutex_unlock` защищают `stop` и `result`.

`runWorker` имеет требуемую pthread сигнатуру:

```cpp
void* runWorker(void* argument);
```

Аргумент преобразуется к `Worker*`. Все потоки находятся в одном процессе, поэтому указатели в `Worker` действительны для каждого из них.

```cpp
pthread_create(&threads[i], nullptr, runWorker, &workers[i])
```

1. `&threads[i]` — куда записать идентификатор созданного потока.
2. `nullptr` — стандартные атрибуты потока.
3. `runWorker` — функция потока.
4. `&workers[i]` — аргумент, который попадёт в `runWorker(void*)`.

```cpp
pthread_join(threads[i], nullptr)
```

Первый аргумент задаёт ожидаемый поток. Второй мог бы получить значение, возвращённое функцией потока, но программе оно не требуется.

## Задача 5 — WinAPI CreateProcess и CreateSemaphore

Файл: `win-process/main.cpp`.

Это реализация дополнительного задания `5i`.

### Архитектура

Родительский процесс:

1. Создаёт именованную shared memory через `CreateFileMapping`.
2. Отображает её через `MapViewOfFile`.
3. Создаёт именованный семафор `CreateSemaphore` со значением `1`.
4. Записывает конфигурацию в `SharedState`.
5. Запускает несколько копий самого себя через `CreateProcess` с внутренним аргументом `--worker`.
6. Ждёт дочерние процессы через `WaitForSingleObject`.
7. Читает результат из общей памяти.

Дочерний процесс:

1. Узнаёт свой номер из аргумента командной строки.
2. Открывает mapping через `OpenFileMapping`.
3. Открывает семафор через `OpenSemaphore`.
4. Получает доступ к `SharedState` через `MapViewOfFile`.
5. Перебирает свой диапазон.

### Зачем нужен семафор

У процессов раздельные адресные пространства. Общие данные появляются только благодаря shared memory. Одновременная запись нескольких процессов всё равно создаёт race condition, поэтому семафор со значением `1` используется как межпроцессный mutex:

```text
WaitForSingleObject(semaphore, INFINITE)  -> захват
ReleaseSemaphore(semaphore, 1, nullptr)  -> освобождение
```

Под семафором проверяются и изменяются `stop`, `found` и `result`.

### Аргументы функций общей памяти и процессов

```cpp
CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(SharedState), mappingName.c_str())
```

1. `INVALID_HANDLE_VALUE` — mapping размещается в page file, а не поверх обычного файла.
2. `nullptr` — стандартные атрибуты безопасности.
3. `PAGE_READWRITE` — страницы разрешено читать и изменять.
4. `0` — старшие 32 бита размера mapping.
5. `sizeof(SharedState)` — младшие 32 бита размера.
6. `mappingName.c_str()` — имя, по которому mapping откроют дочерние процессы.

```cpp
MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedState))
```

1. `mapping` — handle объекта общей памяти.
2. `FILE_MAP_ALL_ACCESS` — доступ на чтение и запись.
3. `0` — старшие 32 бита смещения.
4. `0` — младшие 32 бита смещения; отображение начинается с начала.
5. `sizeof(SharedState)` — размер отображаемой области.

```cpp
CreateSemaphoreA(nullptr, 1, 1, semaphoreName.c_str())
```

1. `nullptr` — стандартные атрибуты безопасности.
2. `1` — начальное значение счётчика.
3. `1` — максимальное значение счётчика.
4. Имя, по которому семафор откроют дочерние процессы.

Значения `1, 1` превращают counting semaphore в mutex: одновременно внутрь критической секции проходит только один процесс.

```cpp
CreateProcessA(path, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &child)
```

1. `path` — путь к исполняемому файлу.
2. `command.data()` — изменяемая строка командной строки дочернего процесса.
3. `nullptr` — стандартные атрибуты безопасности процесса.
4. `nullptr` — стандартные атрибуты безопасности главного потока.
5. `FALSE` — handles родителя не наследуются.
6. `0` — дополнительные флаги создания не нужны.
7. `nullptr` — наследовать переменные окружения родителя.
8. `nullptr` — наследовать текущий каталог родителя.
9. `&startup` — параметры запуска.
10. `&child` — структура, куда WinAPI запишет handles и идентификаторы процесса и его главного потока.

## Задача 6 — fork и process-shared pthread mutex

Файл: `fork/main.cpp`.

Это реализация дополнительного задания `6h`.

Основные функции:

- `mmap(..., MAP_SHARED | MAP_ANONYMOUS, ...)` создаёт общую область памяти;
- `fork()` создаёт дочерний процесс;
- `waitpid` ждёт дочерний процесс;
- `_exit` завершает ребёнка без повторного выполнения буферизованного вывода родителя;
- `munmap` освобождает mapping.

Обычный `pthread_mutex_t` по умолчанию предназначен для потоков одного процесса. Для работы между процессами создаётся атрибут:

```cpp
pthread_mutexattr_setpshared(&attr, PTHREAD_PROCESS_SHARED);
```

Mutex физически находится внутри `SharedState` в общей `mmap` памяти. Поэтому все процессы обращаются к одному объекту синхронизации.

После `fork` каждый ребёнок получает копию обычной памяти родителя, но страницы `MAP_SHARED` остаются общими.

Аргументы `mmap`:

```cpp
mmap(nullptr, sizeof(SharedState), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0)
```

1. `nullptr` — адрес выбирает ядро.
2. `sizeof(SharedState)` — размер области.
3. `PROT_READ | PROT_WRITE` — разрешены чтение и запись.
4. `MAP_SHARED` делает изменения видимыми всем процессам; `MAP_ANONYMOUS` означает, что mapping не связан с файлом.
5. `-1` — файловый дескриптор отсутствует для anonymous mapping.
6. `0` — смещение в файле; для anonymous mapping не используется.

```cpp
pthread_mutexattr_setpshared(&attr, PTHREAD_PROCESS_SHARED)
```

- `&attr` — изменяемый объект атрибутов;
- `PTHREAD_PROCESS_SHARED` — mutex разрешено использовать разным процессам.

## Задача 7 — MPI point-to-point

Файл: `mpi-point/main.cpp`.

### Основные понятия MPI

- **process** — отдельный процесс с собственным адресным пространством;
- **communicator** — группа процессов, внутри которой выполняется обмен;
- `MPI_COMM_WORLD` — communicator, содержащий все запущенные процессы;
- **rank** — уникальный номер процесса внутри communicator;
- **size** — количество процессов в communicator.

Получение rank и size:

```cpp
MPI_Init(&argc, &argv);
MPI_Comm_rank(MPI_COMM_WORLD, &rank);
MPI_Comm_size(MPI_COMM_WORLD, &size);
```

Rank лежит в диапазоне `[0, size)`. В программе rank одновременно является номером worker. Rank `0` также выполняет роль координатора.

### Point-to-point обмен

Используются операции между конкретными отправителем и получателем:

- `MPI_Send` — блокирующая отправка;
- `MPI_Recv` — блокирующее получение;
- `MPI_UINT64_T` — MPI тип для `uint64_t`;
- tag `0` — сообщение worker → rank 0;
- tag `1` — ответ rank 0 → worker.

```cpp
MPI_Send(message.data(), 2, MPI_UINT64_T, destination, 1, MPI_COMM_WORLD)
```

1. Адрес отправляемого буфера.
2. Количество элементов в буфере.
3. Тип одного элемента.
4. Rank получателя.
5. Tag сообщения.
6. Communicator, внутри которого выполняется обмен.

```cpp
MPI_Recv(received.data(), 2, MPI_UINT64_T, source, 0, MPI_COMM_WORLD, MPI_STATUS_IGNORE)
```

Первые три аргумента описывают принимающий буфер. Затем идут rank отправителя, ожидаемый tag и communicator. Последний аргумент обычно получает структуру `MPI_Status`; `MPI_STATUS_IGNORE` означает, что дополнительная информация о сообщении не нужна.

Сообщение подходит только при совпадении communicator, отправителя, получателя и tag. Tag позволяет различать несколько логических типов сообщений между одной парой процессов.

Сообщение состоит из двух чисел:

```text
message[0] = найден ли пароль
message[1] = индекс пароля
```

### Зачем поиск разбит на rounds

MPI процессы не разделяют общий `stop`. Если каждый rank сразу начнёт перебирать весь свой огромный диапазон, найденный результат долго не дойдёт до остальных. Поэтому диапазон каждого rank разделён на chunks по 4096 индексов.

После каждого chunk:

1. Rank `0` получает состояние от всех остальных rank.
2. Выбирает найденный результат, если он есть.
3. Отправляет общее состояние обратно всем rank.
4. Все процессы либо завершаются, либо переходят к следующему round.

Все rank должны выполнять `Send` и `Recv` в согласованном порядке. Иначе возможен deadlock: один процесс будет ждать сообщение, которое другой процесс никогда не отправит.

## Задача 8 — MPI collective

Файл: `mpi-collective/main.cpp`.

Collective операция одновременно включает все процессы communicator. В этой задаче используется:

```cpp
MPI_Allreduce(..., MPI_MAX, MPI_COMM_WORLD);
```

`MPI_Allreduce`:

1. Берёт локальное значение каждого rank.
2. Объединяет значения операцией `MPI_MAX`.
3. Отправляет итог каждому rank.

```cpp
MPI_Allreduce(&localFound, &anyFound, 1, MPI_UINT64_T, MPI_MAX, MPI_COMM_WORLD)
```

1. `&localFound` — адрес локального входного значения текущего rank.
2. `&anyFound` — адрес, куда записать общий результат.
3. `1` — количество элементов.
4. `MPI_UINT64_T` — тип элемента.
5. `MPI_MAX` — операция объединения.
6. `MPI_COMM_WORLD` — communicator, все rank которого участвуют в операции.

После каждого chunk выполняются следующие действия:

1. Каждый rank вычисляет `localFound`.
2. Первый `MPI_Allreduce` вычисляет `anyFound`.
3. Если пароль найден, второй `MPI_Allreduce` распространяет `resultIndex`.

Главное правило collective операций: все процессы communicator должны вызвать их в одинаковом порядке. Если один rank вызовет `MPI_Allreduce`, а другой продолжит локальный цикл или вызовет другую collective операцию, программа зависнет.

Отличие от задачи 7:

- задача 7 явно описывает пары отправитель/получатель;
- задача 8 описывает общую операцию над всеми rank;
- после `Allreduce` результат сразу есть у каждого rank, отдельная рассылка от rank `0` не нужна.

## Задача 9 — CUDA

Файл: `cuda/main.cu`.

### Иерархия выполнения

- **grid** — весь запуск kernel;
- **block** — группа CUDA threads;
- **thread** — отдельный GPU поток;
- **SM** — streaming multiprocessor, аппаратный исполнитель блоков.

В программе:

```cpp
searchKernel<<<config.workerCount, threadsPerBlock>>>(...);
```

- `config.workerCount` задаёт число CUDA blocks;
- `threadsPerBlock = 256` задаёт число threads в каждом block;
- общее число CUDA threads равно `workerCount * threadsPerBlock`.

CUDA block планируется на один SM на время своего выполнения. Несколько blocks могут последовательно выполняться на одном SM. Поэтому `workerCount` — количество blocks, а не жёстко закреплённое количество физических SM.

### Индексы CUDA

В kernel доступны встроенные значения:

- `blockIdx.x` — номер текущего block;
- `gridDim.x` — количество blocks в grid;
- `threadIdx.x` — номер thread внутри block;
- `blockDim.x` — количество threads внутри block.

Сначала каждый block получает диапазон:

```cpp
begin = searchSpace * blockIdx.x / gridDim.x;
end = searchSpace * (blockIdx.x + 1) / gridDim.x;
```

Threads внутри block перебирают этот диапазон с шагом `blockDim.x`:

```cpp
for (uint64_t i = begin + threadIdx.x; i < end; i += blockDim.x)
```

Так каждый индекс внутри диапазона block проверяется ровно одним CUDA thread.

### Память CUDA

Используются разные области памяти:

- host memory — обычная память CPU;
- device global memory — `deviceFound`, `deviceResult`, `deviceAlphabet`;
- constant memory — `__constant__ crc64::Crc64 deviceCrc`;
- local memory/registers thread — локальный массив `password`.

Основные функции runtime API:

- `cudaMalloc` выделяет device memory;
- `cudaMemcpy` копирует алфавит и результат между CPU и GPU;
- `cudaMemcpyToSymbol` копирует таблицу CRC в `deviceCrc`;
- `cudaMemset` обнуляет флаг результата;
- `cudaGetLastError` проверяет ошибку запуска kernel;
- `cudaDeviceSynchronize` ждёт завершения kernel;
- `cudaFree` освобождает device memory.

Аргументы основных вызовов:

```cpp
cudaMalloc((void**)&deviceAlphabet, config.alphabet.size())
```

- первый аргумент — адрес host переменной, куда CUDA запишет device pointer;
- второй аргумент — количество выделяемых байт.

```cpp
cudaMemcpy(deviceAlphabet, config.alphabet.data(), config.alphabet.size(), cudaMemcpyHostToDevice)
```

1. Адрес назначения.
2. Адрес источника.
3. Количество байт.
4. Направление копирования: host → device.

```cpp
cudaMemcpyToSymbol(deviceCrc, &crc, sizeof(crc))
```

1. CUDA symbol в constant memory.
2. Host адрес источника.
3. Количество копируемых байт.

Запуск kernel:

```cpp
searchKernel<<<config.workerCount, threadsPerBlock>>>(config.target, config.searchSpace, config.passwordLength, deviceAlphabet, config.alphabet.size(), deviceFound, deviceResult)
```

Параметры между `<<< >>>` относятся к организации запуска:

1. `config.workerCount` — количество blocks в grid.
2. `threadsPerBlock` — количество threads в каждом block.

Параметры между обычными скобками передаются в каждый CUDA thread:

1. Искомая CRC64.
2. Общее количество паролей.
3. Длина пароля.
4. Device pointer на алфавит.
5. Размер алфавита.
6. Device pointer на состояние поиска.
7. Device pointer для найденного индекса.

Constant memory подходит для CRC таблицы: все threads только читают один объект, а данные не изменяются во время kernel.

### CUDA atomics

`found` имеет три состояния:

```text
0 — результат не найден
1 — один thread зарезервировал право записать результат
2 — result полностью записан и готов для host
```

Используются:

- `atomicAdd(found, 0)` как атомарное чтение флага;
- `atomicCAS(found, 0, 1)` выбирает единственный thread-победитель;
- победитель записывает `result`;
- `atomicExch(found, 2)` сообщает, что запись завершена.

Промежуточное состояние `1` не позволяет host или другому thread считать незавершённую запись готовым результатом.

### Почему длина ограничена 64

В kernel нельзя создать обычный локальный массив с размером, известным только во время выполнения. Поэтому используется:

```cpp
char password[search::maxPasswordLength];
```

`search::validate` запрещает длину больше `64`.

### Прогресс CUDA

Сейчас kernel не печатает прогресс. `printf` из device кода возможен, но он буферизуется, выводит строки в неопределённом порядке и сильно замедляет поиск. Практичный вариант — запускать поиск chunks: host запускает kernel для очередного диапазона, после `cudaDeviceSynchronize` печатает процент и запускает следующий chunk.

## Потоки и процессы: главное отличие

| Механизм | Память | Синхронизация в проекте |
| --- | --- | --- |
| OpenMP threads | общая | OpenMP atomic и critical |
| CreateThread | общая | WinAPI event и critical section |
| pthread | общая | pthread mutex |
| CreateProcess | раздельная | shared mapping и WinAPI semaphore |
| fork | раздельная | shared mmap и process-shared pthread mutex |
| MPI | раздельная, возможно разные компьютеры | сообщения MPI |
| CUDA threads | память GPU по уровням | CUDA atomics |

Race condition возникает, когда несколько исполнителей одновременно обращаются к общим изменяемым данным, и результат зависит от порядка выполнения. Mutex, semaphore, critical section и atomic операции создают определённый порядок доступа.

## Что обычно спрашивают при защите

1. Почему пространство паролей растёт экспоненциально?
2. Как индекс преобразуется в пароль?
3. Почему диапазоны работников не пересекаются?
4. Чем поток отличается от процесса?
5. Зачем shared memory всё равно нужен semaphore или mutex?
6. Что делает `PTHREAD_PROCESS_SHARED`?
7. Что такое MPI rank и communicator?
8. Чем point-to-point операции отличаются от collective?
9. Почему все rank должны вызывать collective операции в одинаковом порядке?
10. Чем CUDA block отличается от CUDA thread и SM?
11. Почему результат CUDA записывается через `atomicCAS`?
12. Зачем таблица CRC хранится в constant memory?
13. Почему частая проверка общего флага может замедлять перебор?
