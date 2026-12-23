# Repeats every experiment, one at a time so that timings do not disturb each other. About 40 minutes on 4 cores.
Set-Location $PSScriptRoot\..
$env:PATH = "$pwd\tools\mingw64\bin;C:\Program Files\Microsoft MPI\Bin;$env:PATH"
New-Item -ItemType Directory -Force results, work | Out-Null
$b = '.\bin\bench.exe'; $h = 'exp,graph,k,threads,batch,delpct,variant,update,combine,solve,restore,total,rounds,touched,invalidated,check'
& $b test | Set-Content results\gate1.txt
& $b quality | Set-Content results\quality.csv
Set-Content results\openmp.csv $h
foreach ($r in 'E10 rgg18','E1 rand19','E1 rgg18','E1 roadNet-CA','E2 rand19','E2 roadNet-CA','E3 rand19','E3 rgg18','E3 roadNet-CA','E4 rand19','E4 rgg18','E4 roadNet-CA','E8 rand19','E8 rgg18','E8 roadNet-CA') {
    $e, $g = $r.Split(' '); "$(Get-Date -Format HH:mm:ss) $r"; & $b $e $g 8 | Add-Content results\openmp.csv
}
Set-Content results\mpi.csv 'tag,input,k,procs,threads,partition,total,update,solve,comm,route,supersteps,bytes,cut_pct,ghosts,edge_imbalance,check'
function Mpi($i, $part, $p, $t) { $a = if ($part -eq 'bfs') { if ($p -eq 1) { 'block' } else { "work/$i.bfs$p" } } else { $part }; mpiexec -n $p bin\mpi_dynamosp.exe work/$i $a $t $(if ($i -match "road|weak") { 3 } else { 9 }) | Add-Content results\mpi.csv }
& $b prep roadNet-CA 2 50000 50 0 work/road50k; & $b prep roadNet-CA 2 1000 50 0 work/road1k
& $b prep rand19 2 50000 50 0 work/rand50k; & $b prep rand19 2 1000 50 0 work/rand1k; & $b prep rgg18 2 50000 50 0 work/rgg50k
foreach ($i in 'road50k','road1k','rand50k','rand1k','rgg50k') { "$(Get-Date -Format HH:mm:ss) mpi $i"; foreach ($p in 1,2,4,8) { Mpi $i bfs $p 1 }; Mpi $i block 1 8; Mpi $i bfs 2 4; Mpi $i bfs 4 2 }   # E5
foreach ($i in 'road50k','rgg50k') { foreach ($q in 'block','hash') { foreach ($p in 2,4,8) { Mpi $i $q $p 1 } } }   # E7
$j = 0; foreach ($p in 1,2,4,8) { $s = 16 + $j++; & $b prep "rgg$s" 2 ([int](8000 * $p)) 50 0 "work/weak$s"; Mpi "weak$s" block $p 1 }   # E6
"$(Get-Date -Format HH:mm:ss) finished"
