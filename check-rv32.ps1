param([string]$CC='riscv64-unknown-elf-gcc')
$ErrorActionPreference='Stop'
Push-Location $PSScriptRoot
try {
 New-Item -ItemType Directory -Force rv32 | Out-Null
 foreach($f in 'common/screen_driver.c','bw/screen_bw.c','color/e6_color.c','ports/riscv/e6_riscv.c'){
  $out='rv32/'+[IO.Path]::GetFileNameWithoutExtension($f)+'.o'
  & $CC -march=rv32imac -mabi=ilp32 -std=c11 -Os -ffreestanding -Wall -Wextra -Werror -DE6_BOARD_SPI_MHZ=8 -Iinclude -c $f -o $out
  if($LASTEXITCODE){throw $f}
 }
} finally {Pop-Location}
