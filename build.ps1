# Builds both programs with the portable GCC in tools\ and MS-MPI. On Linux use CMakeLists.txt.
$r = $PSScriptRoot; $env:PATH = "$r\tools\mingw64\bin;$env:PATH"
$mpi = "$r\tools\msmpisdk\PFiles\Microsoft SDKs\MPI"
New-Item -ItemType Directory -Force "$r\bin" | Out-Null
$f = '-std=c++17','-O3','-march=native','-fopenmp','-Wall','-static'
& g++ @f "$r\src\bench.cpp" -o "$r\bin\bench.exe"; if ($LASTEXITCODE) { exit 1 }
& g++ @f "-I$mpi\Include" "$r\src\mpi_main.cpp" "$mpi\Lib\x64\msmpi.lib" -o "$r\bin\mpi_dynamosp.exe"; if ($LASTEXITCODE) { exit 1 }
"build ok"
